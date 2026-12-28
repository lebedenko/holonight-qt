# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Disposable ownership probes. No timing samples enter the desktop series."""

import json
import subprocess
from pathlib import Path

from creation_fixtures import fixtures
from desktop import environment, receive, plugins
from fixtures import HEADER, SHARED
from idle_diagnostics import ICONS
from probe import BUILD, PREFIX
from recycling import fixture

BINARY = BUILD / "benchmarks/lifecycle_fixture"
WINDOW = "Window { width: 800; height: 600; visible: true\n"


def scenes(directory):
    fixtures(directory)
    sources = {
        "retain": "",
        "bounded": "",
        "L0Empty": "",
        "L0WindowReuse": "",
        "L1Widgets": "",
        "L1Quick": "",
        "L9": "",
        "L3": """property int page: 0
                property QtObject current: loader.item
                property int loaded: loader.item ? loader.item.number : 0
                Loader { id: loader; sourceComponent: page===1 ? first : page===2 ? second : null }
                Component { id: first; C.Button { property int number: 1 } }
                Component { id: second; HnSurfaceFrame { property int number: 2 } }""",
    }
    for kind in ("C.Popup", "C.Menu", "C.Dialog", "HnCommandPalette"):
        for mode in ("Fresh", "Reuse"):
            sources["L2" + kind.split(".")[-1] + mode] = (
                f"property alias popup: target\n{kind} {{ id: target; width: 340; height: 240 }}"
            )
    for kind in ("C.Button", "HnIconButton"):
        sources["L4" + kind.split(".")[-1]] = (
            f"property int items: controls.count\nGrid {{ columns: 10; Repeater {{ id: controls; model: 100; {kind} {{ width: 32; height: 32 }} }} }}"
        )
    for name, props in {
        "L7Resource": ICONS["resource"],
        "L7Sync": ICONS["themed"],
        "L7Deferred": ICONS["deferred"],
        "L8Sync": ICONS["themed"],
        "L8Pair": ICONS["themed"],
        "L8Outstanding": ICONS["deferred"],
        "L7Pressure": 'size: 192; name: "pressure-" + serial',
    }.items():
        sources[name] = f"""readonly property QtObject provider: HnIconProvider
          readonly property bool resolved: icon.children[0].status === Image.Ready
          HnIcon {{ id: icon; {props} }}"""
    # Each distinct SVG charges over 160 KiB against the production 32 MiB cache.
    folder = directory / "Fixture/actions"
    svg = (folder / "fixture-0.svg").read_bytes() + b" " * 163840
    for i in range(1, 251):
        (folder / f"pressure-{i}.svg").write_bytes(svg + b" " * i)
    result = {}
    for name, body in sources.items():
        path = directory / (name + ".qml")
        path.write_text(HEADER + SHARED + WINDOW + body + "\n}\n")
        result[name] = path
    for kind in ("standard", "shared", "rich"):
        for reuse in (False, True):
            scene = fixture(directory, kind, reuse)
            result["L5" + scene] = directory / (scene + ".qml")
    source = (
        Path("demo/Main.qml")
        .read_text()
        .replace("id: root", "id: root\n    property alias view: measured", 1)
    )
    source = source.replace(
        "cacheBuffer: 640",
        "id: measured\n                            cacheBuffer: 640",
        1,
    )
    source = source.replace("id: tabBar", "id: tabBar\n            currentIndex: 2", 1)
    result["L6"] = directory / "Navigation.qml"
    result["L6"].write_text(source)
    return result


def assess(row):
    points = [p for p in row["points"] if p["phase"] != "watching"]
    if row["scenario"] == "L9":
        active = [p for p in row["points"] if p["phase"] == "watching"]
        if len(active) != 1 + row["count"] // 25 or any(
            p["watches"] <= points[0]["watches"] for p in active
        ):
            raise ValueError("Missing watch registrations")
    n = row["count"]
    expected = (
        [0] + [i for i in range(1, n + 1) if i in (1, 5, n) or i % 25 == 0] + [n] * 4
    )
    if [p["cycle"] for p in points] != expected or [p["phase"] for p in points] != [
        "start"
    ] + ["cycle"] * (len(expected) - 5) + ["unloaded", "gc", "teardown", "trim"]:
        raise ValueError("Diagnostic checkpoints")
    for p in points:
        if sum(p["created"].values()) - sum(p["destroyed"].values()) != p["live"]:
            raise ValueError("Destruction accounting")
    final = points[-2]
    if (
        final["live"]
        or final["timers"]
        or final["windows"]
        or final["created"] != final["destroyed"]
    ):
        raise ValueError(
            f"Incomplete teardown {final['live']} objects, {final['windows']} windows"
        )
    scenario = row["scenario"]
    if scenario == "L9" and final["callbacks"] != n:
        raise ValueError("Observer multiplicity")
    if scenario.startswith("L5"):
        d = points[-5]["details"]
        if not 0 < d["live"] <= d["peak"] <= 32 or bool(
            d["reused"]
        ) != scenario.endswith("Reuse"):
            raise ValueError(f"Invalid delegate pool {d}")
    cycles = points[1:-4]
    growth = [
        k
        for k in ("live", "windows", "descriptors", "threads", "watches")
        if len(cycles) >= 3 and cycles[-1][k] > cycles[-2][k] > cycles[-3][k]
    ]
    if scenario in ("retain", "bounded") and ("live" in growth) != (
        scenario == "retain"
    ):
        raise ValueError("Retention control")
    return growth


def run(env, scenario, path, count):
    from lifecycle import resources

    row = dict(scenario=scenario, count=count, points=[])
    with subprocess.Popen(
        [BINARY, scenario, str(count), path],
        env=env,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
    ) as proc:
        root = Path(f"/proc/{proc.pid}")
        try:
            while True:
                point = receive(proc, 90)
                row["points"].append(point | resources(root))
                if point["phase"] == "trim":
                    row["plugins"] = plugins(root)
                    if any(
                        not Path(p).is_relative_to(PREFIX)
                        and not Path(p).name.startswith("libholonight_config.so")
                        for p in row["plugins"]
                    ):
                        raise ValueError("Unexpected diagnostic plugin")
                proc.stdin.write(b"+")
                proc.stdin.flush()
                if point["phase"] == "trim":
                    break
            if proc.wait(timeout=10):
                raise RuntimeError("Diagnostic exit")
        finally:
            if proc.poll() is None:
                proc.kill()
    row["growth"] = assess(row)
    return row


def cache_check(lines):
    records = [
        list(map(int, line.split()[1:])) for line in lines if line.startswith("ASSETS ")
    ]
    if not records or any(
        not 0 < cost <= capacity == 32 * 1024 * 1024 for _, _, cost, capacity in records
    ):
        raise ValueError("Invalid asset cache")
    if (
        records[-1][0] != 250
        or not 0 < records[-1][1] < 250
        or records[-1][2] < 31 * 1024 * 1024
    ):
        raise ValueError("Eviction not demonstrated")
    images = [
        list(map(int, line.split()[1:])) for line in lines if line.startswith("IMAGES ")
    ]
    if (
        len(images) != 1
        or not 0 < images[0][0] < 250
        or not 15 * 1024 * 1024 <= images[0][1] <= 16 * 1024 * 1024
    ):
        raise ValueError("Image cache pressure")
    return dict(assets=records, images=images[0])


def diagnose(directory):
    from lifecycle import fingerprint

    paths = scenes(directory)
    meta = dict(
        mode="diagnostics",
        scenarios=list(paths),
        fingerprint=fingerprint(PREFIX),
        commit=subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
        display=subprocess.check_output(["wlr-randr"], text=True),
    )
    (directory / "metadata.json").write_text(json.dumps(meta, indent=2))
    with (directory / "scales.jsonl").open("w") as checks:
        for scale in (1, 1.25, 2, 1.5):
            subprocess.run(
                ["wlr-randr", "--output", "HEADLESS-1", "--scale", str(scale)],
                check=True,
            )
            for case in "BC":
                home = directory / f"{case}-{scale}"
                home.mkdir()
                env = environment(home, case, None)
                env["P6_VERIFY_SCALE"] = "1"
                for name in (
                    "L2HnCommandPaletteReuse",
                    "L5richReuse",
                    "L6",
                    "L7Deferred",
                    "L8Outstanding",
                ):
                    row = run(env, name, paths[name], 5)
                    if row["points"][-1]["dpr"] != scale:
                        raise ValueError(
                            f"Unexpected fixture scale {name} {row['points'][-1]['dpr']} expected {scale}"
                        )
                    print(
                        json.dumps(dict(row, case=case, scale=scale)),
                        file=checks,
                        flush=True,
                    )
    # Both the platform plugin and Core link a private resolver. Isolate
    # Core so GDB reads the instance that actually handled the requests.
    home = directory / "A"
    home.mkdir()
    env = environment(home, "A", None)
    args = [BINARY, "L7Pressure", "250", paths["L7Pressure"]]
    out = subprocess.run(
        [
            "gdb",
            "-nx",
            "-batch",
            "-iex",
            "set debuginfod enabled off",
            "-x",
            "benchmarks/lifecycle_cache.gdb",
            "--args",
            *args,
        ],
        input="+" * 32,
        env=env,
        capture_output=True,
        text=True,
        timeout=180,
        check=True,
    )
    (directory / "cache.log").write_text(out.stdout + out.stderr)
    (directory / "cache.json").write_text(
        json.dumps(cache_check(out.stdout.splitlines()))
    )

    attribution(directory, paths)
    with (directory / "diagnostics.jsonl").open("w") as raw:
        for case in "BC":
            home = directory / case
            home.mkdir()
            env = environment(home, case, None)
            for scenario, path in paths.items():
                count = 100 if scenario.startswith(("L5", "L6", "L8")) else 250
                for rep in range(3):
                    print(case, scenario, rep, flush=True)
                    row = run(env, scenario, path, count)
                    print(
                        json.dumps(dict(row, case=case, rep=rep)), file=raw, flush=True
                    )
    diagnostic_report(directory)


def attribution(directory, paths):
    from lifecycle import observe, matched
    from tempfile import TemporaryDirectory

    with (directory / "owners.jsonl").open("w") as raw, (
        directory / "rejected.jsonl"
    ).open("w") as rejected:

        def save(row):
            print(json.dumps(row), file=raw, flush=True)

        for app in ("widgets", "quick", "gallery"):

            def collect(p, i, attempt, order, rows):
                for case in order:
                    print("owners", app, case, flush=True)
                    with TemporaryDirectory(dir=directory) as name:
                        row = dict(
                            app=app,
                            case=case,
                            integration=case,
                            count=50,
                            attempt=attempt,
                        )
                        rows.append(row)
                        observe(Path(name), PREFIX, row, owners=True)
                        if not all(
                            sum(p["owners"].values()) == p["objects"]
                            for p in row["points"]
                        ):
                            raise ValueError("Incomplete owner census")

            matched([(1, 0, "ABC")], collect, save, rejected)
    for case in "AC":
        with TemporaryDirectory(dir=directory) as name:
            env = environment(Path(name), case, None)
            for scene in ("L0Empty", "L1Widgets", "L2PopupFresh", "L8Outstanding"):
                print("memcheck", case, scene, flush=True)
                log = directory / f"memcheck-{case}-{scene}"
                subprocess.run(
                    [
                        "valgrind",
                        "--tool=memcheck",
                        "--leak-check=full",
                        "--show-leak-kinds=definite",
                        "--num-callers=32",
                        f"--log-file={log}",
                        BINARY,
                        scene,
                        "10",
                        paths[scene],
                    ],
                    env=env,
                    timeout=300,
                    check=True,
                    input=b"+" * 12,
                    stdout=subprocess.DEVNULL,
                )
        with TemporaryDirectory(dir=directory) as name:
            print("massif", case, flush=True)
            path = directory / f"widgets-{case}"
            row = dict(app="widgets", integration=case, count=250)
            observe(Path(name), PREFIX, row, massif=path)
            path.with_suffix(".json").write_text(json.dumps(row))


def diagnostic_report(directory):
    from collections import Counter
    from lifecycle import validate

    rows = [
        json.loads(line)
        for line in (directory / "diagnostics.jsonl").read_text().splitlines()
    ]
    meta = json.loads((directory / "metadata.json").read_text())
    expected = [(c, s, i) for c in "BC" for s in meta["scenarios"] for i in range(3)]
    if [(row["case"], row["scenario"], row["rep"]) for row in rows] != expected:
        raise ValueError("Incomplete diagnostic schedule")
    findings = []
    for row in rows:
        points = row["points"]
        findings.append(
            dict(
                case=row["case"],
                scenario=row["scenario"],
                rep=row["rep"],
                growth=assess(row),
                live=points[-5]["live"],
                details=points[-5]["details"],
                peak=max(p["private_kib"] for p in points),
                teardown=[p["private_kib"] for p in points[-5:]],
                heap=[p["heap"] for p in points[-5:]],
            )
        )
    owners = {}
    for line in (directory / "owners.jsonl").read_text().splitlines():
        row = json.loads(line)
        validate(row)
        start = Counter(row["points"][0]["owners"])
        end = Counter(row["points"][-1]["owners"])
        owners[row["app"] + "/" + row["integration"]] = dict(
            added=end - start, removed=start - end
        )
    if len(owners) != 9:
        raise ValueError("Incomplete owner census")
    scales = set()
    for line in (directory / "scales.jsonl").read_text().splitlines():
        row = json.loads(line)
        assess(row)
        if row["points"][-1]["dpr"] != row["scale"]:
            raise ValueError("Incorrect scale")
        scales.add((row["case"], row["scenario"], row["scale"]))
    if len(scales) != 40:
        raise ValueError("Incomplete scale checks")
    heaps = {}
    for case in "AC":
        row = json.loads((directory / f"widgets-{case}.json").read_text())
        validate(row)
        heaps[case] = [p["heap_bytes"] for p in row["points"] if not p["idle"]]
    result = dict(
        scale_checks=len(scales),
        massif=heaps,
        fixtures=findings,
        owners=owners,
        cache=cache_check((directory / "cache.log").read_text().splitlines()),
    )
    (directory / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    return result
