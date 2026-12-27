# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Disposable Qt observations. Never used in timed desktop applications."""

import json
import subprocess
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from xml.etree import ElementTree

from creation_fixtures import fixtures
from desktop import environment
from desktop_report import APPS
from fixtures import HEADER, SHARED
from probe import BUILD, PREFIX

ICONS = {
    "resource": 'source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"',
    "themed": 'name: "fixture-0"',
    "deferred": 'asynchronous: true; name: "fixture-0"',
    "missing": 'name: "p5-absent"',
    "fallback": 'names: ["p5-absent", "fixture-0"]',
    "hidden": 'visible: root.reveal; asynchronous: true; name: "fixture-0"',
}


def page(scene, count):
    body = {
        "empty": "",
        "shared": "HnSurfaceFrame { width: 32; height: 32 }",
        "provider": "Component.onCompleted: { void HnIconProvider.themeRevision }",
        "watcher": """property int revision: HnAppearance.revision
            onRevisionChanged: if (observing) effectiveChanges++""",
    }.get(scene)
    if scene == "watcherIdle":
        body = "property int revision: HnAppearance.revision"
    if scene in ("active", "inactive"):
        body = """
        Rectangle { width: 10; height: 10
          NumberAnimation on x { id: anim; from: 0; to: 50; duration: 500
              loops: Animation.Infinite; running: %s }
        }
        property int animations: anim.running ? 1 : 0
        """ % str(scene == "active").lower()
    if body is None:
        props = ICONS.get(scene, ICONS["themed"])
        body = f"""
        property bool reveal: false
        property int resolved: icons.count && icons.itemAt(0) && icons.itemAt(0).resolvedName ? 1 : 0
        Grid {{ columns: 10
          Repeater {{ id: icons; model: {count}
            HnIcon {{ {props} }}
          }}
        }}
        """
        if scene == "destroyed":
            body += (
                "Component.onCompleted: Qt.callLater(function() { icons.model = 0 })"
            )
        if scene == "hidden":
            body += "Timer { interval: 250; running: root.observing; onTriggered: root.reveal = true }"
    imports = HEADER if scene == "empty" else HEADER + SHARED
    return imports + """
    Window {
      id: root
      visible: true
      width: 256
      height: 256
      property bool observing: false
      property int effectiveChanges: 0
      function idleBegin(): void { observing = true }
      function idleEnd(): void { observing = false }
    """ + body + "\n}\n"


def matrix():
    for scene in (
        "empty",
        "shared",
        "provider",
        "destroyed",
        "engines",
        "inactive",
        "active",
        "watcher",
        "watcherIdle",
    ):
        yield scene, 1, False
    for scene in ICONS:
        for count in (1, 100):
            yield scene, count, False
    for scene in ("provider", "themed", "engines"):
        yield scene, 1, True
    for app in APPS:
        for case in ("A", "B"):
            yield app + "-" + case, 1, False
        for suppress in (False, True):
            yield app, 1, suppress


def bindings(path):
    trace = ElementTree.parse(path)
    events = {e.get("index"): e for e in trace.findall("eventData/event")}
    spans = [
        (int(s.get("startTime")), events[s.get("eventIndex")])
        for s in trace.iter("range")
    ]

    def marker(name):
        [stamp] = [t for t, e in spans if e.findtext("details") == name]
        return stamp

    start, end = marker("idleBegin"), marker("idleEnd")
    if start >= end:
        raise ValueError("Invalid QML observation interval")
    return Counter(
        f"{e.findtext('filename')}:{e.findtext('line')} {e.findtext('details')}"
        for t, e in spans
        if start <= t < end and e.findtext("type") == "Binding"
    )


def changes(path, log, duration):
    # Debugger startup can exceed the settling interval.
    deadline = time.monotonic() + 30
    while "P5_WATCH_READY" not in log.read_text(errors="replace"):
        if time.monotonic() > deadline:
            raise TimeoutError("Watcher did not reach observation boundary")
        time.sleep(0.025)
    time.sleep(duration * 0.1 / 1000)
    original = path.read_text()
    target = path.with_name("target")
    replacement = path.with_name("replacement")
    for action in ("noise", "replace", "delete", "recreate", "link", "retarget"):
        if action == "noise":
            path.with_name("noise").touch()
        elif action == "delete":
            path.unlink()
        elif action in ("link", "retarget"):
            target = target.with_name(action)
            target.write_text(
                original.replace("1.0", "1.5" if action == "link" else "1.25")
            )
            replacement.symlink_to(target)
            replacement.replace(path)
        else:
            replacement.write_text(original.replace("1.0", "1.25"))
            replacement.replace(path)
        time.sleep(duration * 0.13 / 1000)


def observe(root, job, smoke, tool="events"):
    scene, count, suppress, rep = job
    directory = root / f"{scene}-{count}-{int(suppress)}-{rep}-{tool}"
    directory.mkdir()
    config = directory / "config"
    config.mkdir()
    app, _, case = scene.partition("-")
    env = environment(config, case or "C", 1)
    settle, duration = (500, 1200) if smoke else (5000, 20000)
    env.update(
        QT_PLUGIN_PATH=str(BUILD / "benchmarks/idle") + ":" + env["QT_PLUGIN_PATH"],
        QT_QPA_GENERIC_PLUGINS="idle_observer",
        IDLE_SETTLE=str(settle),
        IDLE_DURATION=str(duration),
    )
    env.pop("IDLE_SUPPRESS", None)
    env.pop("IDLE_PAGE", None)
    env.pop("IDLE_REFRESH", None)
    if scene == "watcher":
        env["IDLE_WATCHER"] = "1"
    if suppress:
        env["IDLE_SUPPRESS"] = "1"
    if app in APPS:
        command = [PREFIX.parent / "bin" / ("holonight_" + APPS[app])]
    else:
        path = directory / "Window.qml"
        path.write_text(page(scene, count))
        env.update(
            IDLE_THEME_ROOT=str(root),
            IDLE_ENGINES="2" if scene == "engines" else "1",
            IDLE_PAGE=str(path),
        )
        command = [BUILD / "benchmarks/idle_fixture"]
    trace = directory / "trace.qtd"
    if tool == "qml":
        command = [
            "qmlprofiler",
            "-o",
            trace,
            BUILD.parent / "profile-qml/benchmarks/idle_fixture",
        ]
    if tool == "calls":
        env["DEBUGINFOD_URLS"] = ""
        command = [
            "gdb",
            "-nx",
            "-q",
            "-batch",
            "-x",
            "benchmarks/idle_calls.gdb",
            "--args",
            *command,
        ]
    if tool == "files":
        command = [
            "strace",
            "-f",
            "-ttt",
            "-yy",
            "-e",
            "trace=%file,read,inotify_add_watch,inotify_rm_watch",
            "-o",
            directory / "files.log",
            *command,
        ]
        env["HOLONIGHT_ICON_TRACE"] = str(directory / "icons.jsonl")
    with (directory / "process.log").open("w") as log, subprocess.Popen(
        command,
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=log,
        text=True,
    ) as proc:
        try:
            if scene == "watcher" and tool != "qml":
                changes(config / "appearance.toml", directory / "process.log", duration)
            output = proc.communicate(timeout=45)[0]
        finally:
            if proc.poll() is None:
                proc.kill()
    (directory / "stdout").write_text(output)
    if proc.returncode:
        raise RuntimeError(f"Probe failed in {directory}")
    row = dict(scene=scene, count=count, suppressed=suppress, rep=rep, tool=tool)
    if tool == "qml":
        return dict(row, bindings=bindings(trace))
    [result] = [
        json.loads(line) for line in output.splitlines() if line.startswith("{")
    ]
    if tool == "calls":
        calls = Counter()
        for line in output.splitlines():
            if line.startswith("IDLE_CALL "):
                _, stamp, name = line.split()
                if result["start_ms"] <= int(stamp) / 1e6 < result["end_ms"]:
                    calls[name] += 1
        result["calls"] = calls
        if result["polls"] and not calls["Holonight::IconThemeContext::current"]:
            raise ValueError(f"Provider calls missing in {directory}")
    if tool == "files":
        calls = Counter()
        for line in (directory / "files.log").read_text(errors="replace").splitlines():
            fields = line.split(maxsplit=2)
            if (
                len(fields) == 3
                and fields[1].replace(".", "").isdigit()
                and result["start_ms"] <= float(fields[1]) * 1000 < result["end_ms"]
            ):
                call = fields[2].split("(")[0]
                if "appearance.toml" in line:
                    calls["document_" + call] += 1
                if "inotify" in line or call != "read":
                    calls[call] += 1
        result["filesystem"] = calls
        icons = directory / "icons.jsonl"
        result["lifetime_lookups"] = (
            len(icons.read_text().splitlines()) if icons.exists() else 0
        )
    validate(scene, result, suppress)
    return row | result


def validate(scene, result, suppress):
    if result["end_ms"] <= result["start_ms"]:
        raise ValueError("Empty observation")
    if result["polls"] != result["timers"].get("QTimer parent=HnIconProvider 200ms", 0):
        raise ValueError("Unexpected provider timer ownership or interval")
    if suppress and result["polls"]:
        raise ValueError("Suppression failed")
    if scene in ("active", "inactive") and bool(result["swaps"]) != (scene == "active"):
        raise ValueError("Invalid animation control")
    if scene == "watcher" and result["effectiveChanges"] != 5:
        raise ValueError("Incorrect document transitions")
    if (
        scene in ("themed", "deferred", "fallback", "hidden", "engines")
        and not result["resolved"]
    ):
        raise ValueError(f"Icon did not resolve in {scene}")


def diagnostics(root, smoke, write):
    fixtures(root)
    jobs = [(*entry, i) for i in range(1 if smoke else 3) for entry in matrix()]
    (root / "schedule.json").write_text(json.dumps(jobs))
    with ThreadPoolExecutor(max_workers=8) as pool:
        for row in pool.map(lambda job: observe(root, job, smoke), jobs):
            write(row)
    if not smoke:
        traces(root, range(3), write)


def traces(root, repetitions, write):
    # qmlprofiler uses a local debug port. Serialize those processes.
    for tool, scenes in [
        ("qml", ["shared", "resource", "themed", "deferred", "active"]),
        ("files", ["themed", "watcher", "watcherIdle", "quick", "gallery", "widgets"]),
        ("calls", ["themed", "watcher", "quick", "gallery"]),
    ]:
        jobs = [(scene, 1, False, i) for i in repetitions for scene in scenes]
        (root / f"schedule-{tool}.json").write_text(json.dumps(jobs))
        with ThreadPoolExecutor(max_workers=1 if tool == "qml" else 4) as pool:
            for row in pool.map(lambda job: observe(root, job, False, tool), jobs):
                write(row)


def refresh(root, original, write):
    """Fresh processes with a fixed phase relative to the 200 ms poll."""
    fixtures(root)
    late = root / "Late"
    (late / "actions").mkdir(parents=True)
    (late / "index.theme").write_bytes(
        (root / "Fixture/index.theme").read_bytes().replace(b"Fixture", b"Late")
    )
    (late / "actions/late.svg").write_bytes(
        (root / "Fixture/actions/fixture-1.svg").read_bytes()
    )
    for deferred in (False, True):
        for rep in range(12):
            variants = [("original", original.resolve() / "lib"), ("staged", PREFIX)]
            for name, prefix in variants[:: 1 if rep % 2 == 0 else -1]:
                directory = root / f"{name}-{deferred}-{rep}"
                directory.mkdir()
                env = environment(directory, "C", 1)
                for key in ("QML_IMPORT_PATH", "LD_LIBRARY_PATH", "QT_PLUGIN_PATH"):
                    env[key] = env[key].replace(str(PREFIX), str(prefix))
                page = directory / "Refresh.qml"
                page.write_text(HEADER + SHARED + """
                Window {
                    visible: true
                    width: 48
                    height: 48
                    readonly property QtObject provider: HnIconProvider
                    readonly property string selected: icon.resolvedName
                    HnIcon { id: icon; names: ["late", "fixture-0"]; asynchronous: %s }
                }
                """ % str(deferred).lower())
                env.update(
                    IDLE_PAGE=str(page),
                    IDLE_REFRESH="1",
                    IDLE_ENGINES="1",
                    IDLE_THEME_ROOT=str(root),
                )
                result = subprocess.check_output(
                    [BUILD / "benchmarks/idle_fixture"], env=env, text=True, timeout=10
                )
                write(
                    dict(
                        tool="refresh",
                        scene=name,
                        rep=rep,
                        deferred=deferred,
                        latency_ms=float(result),
                    )
                )
