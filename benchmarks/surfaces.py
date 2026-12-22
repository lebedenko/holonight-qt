# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Resize a grid inside a fixed window, isolating successive stages of HnSurfaceFrame."""

from pathlib import Path

from fixtures import HEADER, SHARED

TYPES = {
    "Rectangle": "Rectangle",
    "Resolve": "Resolution",
    "Path": "Geometry",
    "SharedPath": "SharedShape",
    "Shape": "LocalShape",
    "Production": "HnSurfaceFrame",
}
SCENES = {
    "surface" + name + suffix: (kind, groups)
    for suffix, groups in [("", 1), ("Mixed", 20)]
    for name, kind in TYPES.items()
}


def components(directory):
    # Take exact binding/function bodies from the checkout. Fail on structural
    # changes instead of silently measuring a different stage.
    source = Path("qml/HnSurfaceFrame.qml").read_text()
    resolve = source.index("    readonly property int appearanceRevision")
    path = source.index("    readonly property string pathData")
    alias = source.index("    default property alias")
    colors = source.index("    function semanticFillColor")
    build = source.index("    function hasChamfer")
    shape = source.index("    Shape {")
    parts = {
        "Resolution": source[:path] + source[colors:build] + "}\n",
        "Geometry": source[:alias] + source[colors:shape] + "}\n",
        "SharedShape": source[:resolve]
        + "    required property string pathData\n"
        + source[colors:build]
        + source[shape:],
        "LocalShape": source,
    }
    for name, body in parts.items():
        (directory / (name + ".qml")).write_text(body)


def scene(kind, groups, counters):
    shared = kind == "SharedShape"
    rectangle = kind == "Rectangle"
    dimensions = """
                width: root.span / 10 - bucket * 0.5
                height: 60 - bucket % 5
"""
    geometry = (
        dimensions
        + """
                borderWidth: 1
                surfaceRole: HnSurfaceRole.Card
                cornerStyleOverride: HnCornerStyle.Hybrid
                chamferedCornersOverride: 1 + bucket % 15
"""
    )
    signals = ""
    if counters and not rectangle:
        signals = "onResolvedShapeChanged: root.resolutions++\n"
        if kind != "Resolution":
            signals += "                onPathDataChanged: root.paths++"
    providers = ""
    if shared:
        providers = "".join(
            f"""
    Geometry {{
        id: provider{i}
        readonly property int bucket: {i}
        {geometry}
        {signals}
    }}
"""
            for i in range(groups)
        )
        ids = ", ".join(f"provider{i}" for i in range(groups))
        providers += f"    readonly property list<Item> sources: [{ids}]"
        signals = "pathData: root.sources[bucket].pathData"
        if counters:
            signals += "\n                onPathDataChanged: root.deliveries++"
    if rectangle:
        geometry = (
            dimensions
            + """
                radius: 6
                color: HoloniightPalette.surfaceElevated
                border.color: HoloniightPalette.borderPassive
                border.width: 1
"""
        )
    return (
        HEADER
        + SHARED
        + f"""
Window {{
    id: root
    minimumWidth: 920
    maximumWidth: 920
    minimumHeight: 600
    maximumHeight: 600
    width: 920
    height: 600
    property real span: 798
    {"property int changes: 0; property int resolutions: 0; property int paths: 0; property int deliveries: 0" if counters else ""}
    function step(i: int): void {{
        {"if (i === 0) { changes = resolutions = paths = deliveries = 0 }" if counters else ""}
        root.span = 800 + (i % 60) * 2
    }}
    {providers}
    Grid {{
        columns: 10
        Repeater {{
            model: 100
            {kind} {{
                required property int index
                readonly property int bucket: index % {groups}
                {geometry}
                {signals}
                {"onWidthChanged: root.changes++" if counters else ""}
            }}
        }}
    }}
}}
"""
    )


def generate(directory):
    components(directory)
    for name, (kind, groups) in SCENES.items():
        for counters in (False, True):
            suffix = "Counts" if counters else ""
            (directory / f"{name}{suffix}.qml").write_text(
                scene(kind, groups, counters)
            )


def verify_counts(directory, smoke, desktop):
    import json

    from probe import probe

    with (directory / "counts.jsonl").open("w") as out:
        for name, (kind, groups) in SCENES.items():
            row = probe(
                directory,
                "rendering",
                name + "Counts",
                "explicit",
                "quick",
                smoke,
                desktop,
            )
            print(json.dumps(dict(scene=name, **row)), file=out, flush=True)
            steps = 6 if smoke else 120
            resolutions = steps * (groups if kind == "SharedShape" else 100)
            if kind == "Rectangle":
                resolutions = 0
            expected = (
                steps,
                steps * 100,
                resolutions,
                0 if kind == "Resolution" else resolutions,
                steps * 100 if kind == "SharedShape" else 0,
                0,
            )
            actual = tuple(
                row[k]
                for k in (
                    "steps",
                    "changes",
                    "resolutions",
                    "paths",
                    "deliveries",
                    "object_delta",
                )
            )
            if actual != expected:
                raise RuntimeError((name, actual, expected))


def verify_geometry(directory):
    from probe import probe

    (directory / "SurfaceCheck.qml").write_text(
        Path("benchmarks/SurfaceCheck.qml").read_text()
    )
    for scale in (1, 1.25):
        row = probe(
            directory,
            "surfaceCheck",
            "SurfaceCheck",
            "explicit",
            "quick",
            False,
            False,
            scale,
        )
        if row["scale"] != scale or row["shapeChanged"] != 1:
            raise RuntimeError(row)
