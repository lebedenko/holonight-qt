# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import os
import runpy
import select
import subprocess
import time
from pathlib import Path

process_stats = runpy.run_path("scripts/measure-startup.py")["process_stats"]
BASE = Path("build/perf").resolve()
PREFIX = BASE / "prefix/lib"
BUILD = Path("build/profile").resolve()
SCENES = {
    "empty": "benchmarks/Empty.qml",
    "shared": "benchmarks/Shared.qml",
    "gallery": "examples/controls-gallery/Main.qml",
}


def memory(root):
    fields = {
        line.split(":")[0]: int(line.split()[1])
        for line in (root / "smaps_rollup").read_text().splitlines()[1:]
    }
    return {
        "pss_kib": fields["Pss"],
        "private_kib": fields["Private_Clean"] + fields["Private_Dirty"],
        "rss_kib": fields["Rss"],
    }


def threads(root):
    result = {}
    for task in (root / "task").iterdir():
        try:
            cpu, _, switches = map(int, (task / "schedstat").read_text().split())
            result[task.name] = [cpu, switches, (task / "comm").read_text().strip()]
        except FileNotFoundError:
            continue
    return result


def line(proc):
    if not select.select([proc.stdout], [], [], 60)[0]:
        raise TimeoutError(proc.args)
    data = proc.stdout.readline().strip()
    if not data:
        raise RuntimeError(f"probe exited early {proc.args}")
    return data


def observe(proc, root):
    before = memory(root)
    first = threads(root)
    start = time.monotonic()
    result = json.loads(line(proc))
    elapsed = time.monotonic() - start
    last = threads(root)
    delta = {
        tid: [(cpu - first[tid][0]) / 1e6, n - first[tid][1], name]
        for tid, (cpu, n, name) in last.items()
        if tid in first
    }
    result.update(
        threads=delta,
        seconds=elapsed,
        cpu_pct=sum(t[0] for t in delta.values()) / (10 * elapsed),
        switches=sum(t[1] for t in delta.values()),
    )
    for k, v in memory(root).items():
        result["growth_" + k] = v - before[k]
    return result


def prepare(directory, mode, scene, case, kind, smoke, desktop):
    config = directory / "appearance.toml"
    config.write_text(
        "version = 2\n[theme]\nscheme='holonight-dark'\n[shape]\nscale=1.0\n"
    )
    env = dict(
        os.environ,
        QT_PLUGIN_PATH=str(PREFIX / "qt6/plugins"),
        QML_IMPORT_PATH=str(PREFIX / "qt6/qml"),
        LD_LIBRARY_PATH=str(PREFIX),
        HOLONIGHT_APPEARANCE_FILE=str(config),
        QT_QPA_PLATFORMTHEME="" if case == "none" else "holonight",
        QT_STYLE_OVERRIDE="Fusion" if case in ("none", "Fusion") else "",
        QT_QUICK_CONTROLS_STYLE={
            "none": "Fusion",
            "Fusion": "Fusion",
            "explicit": "Holonight",
            "auto": "",
        }[case],
    )
    for key in [
        "QML2_IMPORT_PATH",
        "QT_QUICK_CONTROLS_CONF",
        "PERF_SMOKE",
        "PERF_DIAGNOSTIC",
        "HOLONIGHT_ICON_TRACE",
    ]:
        env.pop(key, None)
    if smoke:
        env["PERF_SMOKE"] = "1"
    if not desktop:
        env.update(QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software")
    else:
        env["QT_QPA_PLATFORM"] = "wayland" if env.get("WAYLAND_DISPLAY") else "xcb"
    if mode == "appearance":
        scene = "shared"
    path = Path(SCENES.get(scene, directory / (scene + ".qml"))).resolve()
    command = [BUILD / "benchmarks" / ("profile_" + kind), mode, path]
    return command, env, config


def validate_plugins(root, result, case, kind, scene):
    plugins = sorted(
        {
            s.split()[-1]
            for s in (root / "maps").read_text().splitlines()
            if "/libholonight" in s.lower() or "/libqholonight" in s.lower()
        }
    )
    result["plugins"] = plugins
    if any(
        not p.startswith(str(PREFIX) + "/")
        for p in plugins
        if not Path(p).name.startswith("libholonight_config.so")
    ) or (any("/platformthemes/" in p for p in plugins) != (case != "none")):
        raise RuntimeError(plugins)
    loaded = {Path(p).name for p in plugins}
    if case == "none" and loaded:
        raise RuntimeError(f"Baseline unexpectedly loaded {loaded}")
    if kind in ("widgets", "hybrid") and (
        ("libholonight.so" in loaded) != (case in ("auto", "explicit"))
    ):
        raise RuntimeError(f"Unexpected widget style for {case}: {loaded}")
    if (
        scene in ("shared", "gallery", "icon", "async", "tool", "list")
        and "libholonight_controls_qml.so" not in loaded
    ):
        raise RuntimeError(f"Missing Controls module for {scene}")
    if "style" in result and scene != "empty":
        expected = "Fusion" if case in ("none", "Fusion") else "Holonight"
        if result["style"] != expected or (
            expected == "Holonight"
            and not any(p.endswith("/libholonight_qml.so") for p in plugins)
        ):
            raise RuntimeError((expected, result))


def probe(directory, mode, scene, case, kind, smoke, desktop, scale=None):
    command, env, config = prepare(directory, mode, scene, case, kind, smoke, desktop)
    if scale is not None:
        env["QT_SCALE_FACTOR"] = str(scale)
    with subprocess.Popen(
        command, env=env, text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE
    ) as proc:
        try:
            root = Path(f"/proc/{proc.pid}")
            data = line(proc)
            if data == "reload":
                if scene == "changed" or mode == "surfaceCheck":
                    config.write_text(
                        config.read_text()
                        .replace("dark", "light")
                        .replace("1.0", "1.5")
                    )
                proc.stdin.write("r")
                proc.stdin.flush()
                data = line(proc)
            retained = []
            while data == "cycle":
                retained.append(memory(root))
                proc.stdin.write("c")
                proc.stdin.flush()
                data = line(proc)
            result = observe(proc, root) if data == "idle" else json.loads(data)
            if retained:
                result["cycles"] = retained
                for k, v in retained[-1].items():
                    result["retained_" + k] = v - retained[4][k]
            result.update(process_stats(root, config))
            result.update(memory(root))
            validate_plugins(root, result, case, kind, scene)
            if mode == "appearance":
                expected = int(scene == "changed")
                if (
                    result["readers"] != 1
                    or result["watches"] > 1
                    or result["changes"] != expected * 100
                    or any(
                        result[k] != expected
                        for k in ("appearanceChanged", "shapeChanged", "paletteChanged")
                    )
                ):
                    raise RuntimeError(result)
            proc.communicate("x", timeout=10)
            if proc.returncode:
                raise RuntimeError(command)
            return result
        finally:
            if proc.poll() is None:
                proc.kill()
