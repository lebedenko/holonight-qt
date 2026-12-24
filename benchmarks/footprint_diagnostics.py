# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Separate offscreen probes, heap snapshots and native W8 retention checkpoints."""

import json
import re
import subprocess
from pathlib import Path

import desktop
from desktop_report import APPS, CASES, metrics
from fixtures import fixtures
from footprint_report import parse
from probe import line, prepare, validate_plugins


def probe(directory, kind, scene, style, snapshot=None):
    cmd, env, config = prepare(directory, "footprint", scene, style, kind, False, False)
    config.chmod(0o400)
    if snapshot:
        cmd = [
            "valgrind",
            "--tool=massif",
            "--depth=40",
            "--threshold=0.2",
            f"--massif-out-file={snapshot}.history",
            *cmd,
        ]
    stages = {}
    with subprocess.Popen(
        cmd, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
    ) as proc:
        try:
            root = Path(f"/proc/{proc.pid}")
            for name in (
                ["application", "engine", "rendered"]
                if kind == "quick"
                else ["application"]
            ):
                data = line(proc)
                if data.startswith("{"):
                    result = json.loads(data)
                    if snapshot:
                        subprocess.run(
                            [
                                "vgdb",
                                f"--pid={proc.pid}",
                                "detailed_snapshot",
                                str(snapshot),
                            ],
                            check=True,
                            timeout=45,
                        )
                        result["heap_bytes"] = int(
                            re.search(r"mem_heap_B=(\d+)", snapshot.read_text())[1]
                        )
                    else:
                        validate_plugins(root, result, style, kind, scene)
                elif data != name:
                    raise ValueError(data)
                if not snapshot:
                    stages[name] = parse((root / "smaps_rollup").read_text())[0]
                proc.stdin.write("+")
                proc.stdin.flush()
            if proc.wait(timeout=30):
                raise RuntimeError(cmd)
        finally:
            if proc.poll() is None:
                proc.kill()
    return dict(result, stages=stages)


def cache(directory, scene):
    # Read the real provider before its destructor clears the hash. Keep the
    # Qt-specific debugger expression out of all timing and memory processes.
    cmd, env, _ = prepare(
        directory, "footprint", scene, "explicit", "quick", False, False
    )
    env["DEBUGINFOD_URLS"] = ""
    data = subprocess.check_output(
        [
            "gdb",
            "-nx",
            "-q",
            "-batch",
            "-ex",
            "set breakpoint pending on",
            "-ex",
            "break Holonight::HnIconImageProvider::~HnIconImageProvider",
            "-ex",
            "run",
            "-ex",
            "print this->cache_cost_bytes_",
            "-ex",
            "print this->cache_.d->size",
            "--args",
            *cmd,
        ],
        input="+++",
        text=True,
        env=env,
        timeout=45,
    )
    size, entries = map(int, re.findall(r"^\$\d+ = (\d+)$", data, re.MULTILINE))
    return {"image_bytes": size, "entries": entries}


def collect(directory, meta, envs):
    installed_heaps(directory)
    with (directory / "results.jsonl").open("x") as output:

        def save(**row):
            print(json.dumps(row), file=output, flush=True)

        for index in range(5):
            base = directory / str(index)
            base.mkdir()
            fixtures(base)
            for app in ("quick", "gallery"):
                asset_pages(base, app)
            icon = (base / "icon.qml").read_text()
            (base / "distinct.qml").write_text(
                icon.replace(
                    "HnIconButton {",
                    "HnIconButton { required property int index; icon.color: Qt.rgba(index/100, 0, 0, 1);",
                )
            )
            for case, style in CASES.items():
                for kind in ("gui", "widgets", "quick"):
                    scenes = ["button"]
                    if kind == "quick":
                        scenes = [
                            "empty",
                            "button",
                            "buttons100",
                            "buttons1000",
                            "popup",
                            "icon",
                            "distinct",
                        ]
                    for scene in scenes:
                        if case == "A" and scene in ("icon", "distinct"):
                            continue  # Shared controls require the provider even under Fusion. Compare B and C.
                        root = base / f"{case}-{kind}-{scene}"
                        root.mkdir()
                        path = base / (scene + ".qml")
                        if path.exists():
                            (root / path.name).write_text(path.read_text())
                        result = probe(root, kind, scene, style)
                        save(index=index, kind=kind, scene=scene, case=case, **result)
            for scene in ("icon", "distinct"):
                save(
                    index=index,
                    kind="cache",
                    scene=scene,
                    case="C",
                    **cache(base, scene),
                )
            for case in "BC":
                for scene in ("button", "buttons100"):
                    root = base / f"massif-{case}-{scene}"
                    root.mkdir()
                    (root / (scene + ".qml")).write_bytes(
                        (base / (scene + ".qml")).read_bytes()
                    )
                    result = probe(root, "quick", scene, CASES[case], root / "heap")
                    save(index=index, kind="massif", scene=scene, case=case, **result)
            print("Completed synthetic round", index + 1, flush=True)
    retention(directory, meta, envs)


def retention(directory, meta, envs):
    with (directory / "retention.jsonl").open("x") as output:
        for index in range(5):
            for app in APPS:
                for case in CASES:
                    job = {"app": app, "case": case, "scenario": "W8", "count": 50}
                    row = desktop.observation(
                        job, envs["reference", case], False, output
                    )
                    metrics(row, dict(meta, prefix=meta["prefixes"]["reference"]))
                    print(
                        json.dumps(dict(row, index=index, kind="retention")),
                        file=output,
                        flush=True,
                    )


def installed_heaps(directory):
    """Sample installed Quick applications at the first W8 barrier before navigation."""
    from probe import PREFIX

    for app in ("quick", "gallery"):
        for case in "BC":
            root = directory / f"installed-{app}-{case}"
            root.mkdir()
            env = desktop.environment(root, case, 1)
            env.update(
                QT_PLUGIN_PATH=str(desktop.PROBES) + ":" + env["QT_PLUGIN_PATH"],
                QT_QPA_GENERIC_PLUGINS="desktop_quick",
                DESKTOP_SCENARIO="W8",
                DESKTOP_COUNT="1",
                DESKTOP_APP=app,
            )
            cmd = [
                "valgrind",
                "--tool=massif",
                "--depth=40",
                "--threshold=0.1",
                f"--massif-out-file={root}/history",
                PREFIX.parent / "bin" / ("holonight_" + APPS[app]),
            ]
            with subprocess.Popen(
                cmd, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE
            ) as proc:
                try:
                    row = desktop.receive(proc, 180)
                    if row["cycle"] != 0:
                        raise ValueError(row)
                    (root / "checkpoint.json").write_text(json.dumps(row))
                    subprocess.run(
                        [
                            "vgdb",
                            f"--pid={proc.pid}",
                            "detailed_snapshot",
                            str(root / "heap"),
                        ],
                        check=True,
                        timeout=60,
                    )
                    if "heap_tree=detailed" not in (root / "heap").read_text():
                        raise ValueError("Missing allocation stacks")
                finally:
                    proc.terminate()
                    try:
                        proc.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        proc.kill()


def asset_pages(directory, app):
    """Count present pages spanning inserted QRC buffers in a separate GDB child."""
    from probe import PREFIX

    root = directory / ("assets-" + app)
    root.mkdir()
    env = desktop.environment(root, "C", None)
    env.update(
        QT_PLUGIN_PATH=str(desktop.PROBES) + ":" + env["QT_PLUGIN_PATH"],
        QT_QPA_GENERIC_PLUGINS="desktop_quick",
        DESKTOP_SCENARIO="W8",
        DESKTOP_COUNT="1",
        DESKTOP_APP=app,
        DEBUGINFOD_URLS="",
    )

    def location(path, statement):
        lines = Path(path).read_text().splitlines()
        (number,) = (i for i, line in enumerate(lines, 1) if statement in line)
        return f"{Path(path).name}:{number}"

    script = root / "assets.gdb"
    script.write_text(
        """set disable-randomization off
set breakpoint pending on
set print thread-events off
python
import os
pages = set()
size = os.sysconf('SC_PAGE_SIZE')
end
break INSERT
commands
silent
printf "Payload %ld capacity %ld\\n", bytes.d.size, bytes.d.d->alloc
python
p = int(gdb.parse_and_eval('bytes.d.ptr'))
n = int(gdb.parse_and_eval('bytes.d.d->alloc'))
pages.update(range(p//size, (p+n+size-1)//size))
end
continue
end
break READY
run
python
present = 0
with open('/proc/%s/pagemap' % gdb.selected_inferior().pid, 'rb') as f:
    for page in pages:
        f.seek(page*8)
        present += int.from_bytes(f.read(8), 'little') >> 63
print("Resident", present, "of", len(pages), "pages of", size)
end
""".replace(
            "INSERT",
            location(
                "src/icons/iconthemeresolver.cpp", "cache.insert(path, new CachedAsset"
            ),
        ).replace(
            "READY", location("benchmarks/desktop.cpp", "if (retention) checkpoint(0)")
        )
    )
    data = subprocess.check_output(
        [
            "gdb",
            "-nx",
            "-q",
            "-batch",
            "-x",
            script,
            "--args",
            PREFIX.parent / "bin" / ("holonight_" + APPS[app]),
        ],
        env=env,
        text=True,
        timeout=90,
    )
    (root / "session.log").write_text(data)
    if "Payload " not in data or "Resident " not in data:
        raise ValueError("Missing asset occupancy evidence")
