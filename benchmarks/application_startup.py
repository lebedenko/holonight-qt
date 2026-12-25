# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""P1 installed application startup on Labwc."""

import argparse
import hashlib
import json
import os
import subprocess
import time
from datetime import datetime
from pathlib import Path

import desktop
from desktop_report import APPS, CASES
from footprint import inventory, launch_env, write
from footprint_report import origins, validate_inventory
from probe import BASE, BUILD, PREFIX, memory
from run import metadata
from startup_report import regenerate, sample, schedule


def command(*args):
    return subprocess.check_output(args, text=True, timeout=10).strip()


def output():
    screen, = [s for s in json.loads(command("wlr-randr", "--json")) if s["enabled"]]
    mode, = [m for m in screen["modes"] if m.get("current")]
    if screen["scale"] != 1.25 or abs(mode["refresh"] - 59.997) > .01:
        raise ValueError("Expected 125% at 59.997 Hz")
    return dict(mode, name=screen["name"], scale=screen["scale"])


def machine(native):
    cpu = Path("/sys/devices/system/cpu/cpu0/cpufreq")
    state = dict(affinity=sorted(os.sched_getaffinity(0)), power={
        k: (cpu / k).read_text().strip() for k in ("scaling_governor", "energy_performance_preference")
        if (cpu / k).exists()
    })
    if native:
        pid = command("pgrep", "-xo", "labwc")
        state.update(output=output(), compositor=command(f"/proc/{pid}/exe", "--version"),
                     driver=command("nvidia-smi", "--query-gpu=name,driver_version", "--format=csv,noheader"))
    return state


def cache_env(env, root, reuse=False):
    root.mkdir(parents=True, exist_ok=reuse)
    if reuse and not (root / "driver").is_dir():
        raise ValueError("Missing cache prime")
    for name in ("driver", "qml", "mesa"):
        (root / name).mkdir(exist_ok=reuse)
    return dict(env, XDG_CACHE_HOME=str(root), QML_DISK_CACHE_PATH=str(root / "qml"),
                MESA_SHADER_CACHE_DIR=str(root / "mesa"), __GL_SHADER_DISK_CACHE="1",
                __GL_SHADER_DISK_CACHE_PATH=str(root / "driver"))


def observe(job, env, prefix, wrapper=(), log=None):
    with desktop.application(job["app"], dict(env, DESKTOP_ACK="1"), job, prefix,
                             wrapper=wrapper, stderr=log) as (proc, root, launch):
        row = dict(job, launch=launch)
        row.update(desktop.receive(proc, 60), plugins=desktop.plugins(root), **memory(root))
        proc.stdin.write(b"+")
        proc.stdin.flush()
        if proc.wait(timeout=10):
            raise RuntimeError("Abnormal exit")
        return row


def calibrate(directory, meta, envs, diagnostics):
    displays = {}
    for job in schedule(True, list(meta["prefixes"])):
        if job["index"] != 0 or job["cache"] != "cold":
            continue
        build, case, app = job["build"], job["case"], job["app"]
        prefix = Path(meta["prefixes"][build])
        env = envs[build, case]
        path = directory / "preflight" / build / case / app
        with desktop.application(app, cache_env(env, path / "plain"), prefix=prefix) as (_, root, launch):
            time.sleep(1)
            paths = desktop.plugins(root)
            write(path / "plain.json", dict(plugins=paths, launch=launch, **memory(root)))
            origins(paths, prefix, app, case, meta["files"][build])
        trace = cache_env(env, path / "probe")
        wrapper = []
        if diagnostics:
            trace.update(DESKTOP_TRACE="1", QT_FORCE_STDERR_LOGGING="1", QT_DEBUG_PLUGINS="1", QML_IMPORT_TRACE="1",
                         QT_MESSAGE_PATTERN="[%{time process}] %{message}", LD_DEBUG="statistics")
            wrapper = ["strace", "-D", "-f", "-r", "-e", "trace=%file", "-o", path / "files.log"]
            binary = prefix.parent / "bin" / ("holonight_" + APPS[app])
            (path / "dependencies.txt").write_text(command("readelf", "-d", binary) + "\n" +
                subprocess.check_output(["ldd", binary], env=env, text=True))
        with (path / "probe.log").open("w") as log:
            row = observe(job, trace, prefix, wrapper, log)
        write(path / "probe.json", row)
        sample(meta, row, displays)
    return displays


def probes():
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest()
            for p in sorted(desktop.PROBES.glob("generic/*.so"))}


def run(args, directory, prefixes):
    native = args.scale is None
    metadata(directory, BUILD, args.smoke, native, args.diagnostics)
    meta = json.loads((directory / "metadata.json").read_text())
    files = {k: inventory(p.parent) for k, p in prefixes.items()}
    validate_inventory(files, args.changed)
    state = machine(native)
    meta.update(state, probes=probes(), files=files, changed=args.changed, scale=args.scale or 1.25,
                platform="wayland" if native else "offscreen", mapping="unavailable",
                prefixes={k: str(p) for k, p in prefixes.items()})
    write(directory / "metadata.json", meta)
    envs = {(k, c): launch_env(directory, k, c, args.scale, p)
            for k, p in prefixes.items() for c in CASES}
    displays = calibrate(directory, meta, envs, args.diagnostics)
    if args.diagnostics:
        return
    with (directory / "samples.jsonl").open("w") as stream:
        for job in schedule(args.smoke, list(prefixes)):
            build, case = job["build"], job["case"]
            warm = job["cache"] == "warm"
            path = directory / "cache" / str(job["turn"]) / build / case / job["app"]
            path /= "warm" if warm else str(job["index"])
            row = job
            try:
                if native and job["index"] == -1 and output() != state["output"]:
                    raise ValueError("Display changed")
                env = cache_env(envs[build, case], path, warm and job["index"] >= 0)
                row = observe(job, env, prefixes[build])
                sample(meta, row, displays)
            except Exception as error:
                write(directory / "rejected.json", dict(row, error=str(error)))
                raise
            print(json.dumps(row), file=stream, flush=True)
    if (state != machine(native) or probes() != meta["probes"]
            or files != {k: inventory(p.parent) for k, p in prefixes.items()}):
        raise ValueError("Environment or installation changed")
    write(directory / "metadata.json", dict(meta, complete=True))
    regenerate(directory)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--scale", type=float)
    parser.add_argument("--diagnostics", action="store_true")
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--changed", action="append", default=[])
    args = parser.parse_args()
    if args.report:
        regenerate(args.report)
        return
    if args.scale is not None and not args.smoke:
        parser.error("Offscreen requires --smoke")
    prefixes = {"reference": PREFIX}
    if args.baseline or args.candidate:
        if not (args.baseline and args.candidate):
            parser.error("Specify both installations")
        prefixes = {k: getattr(args, k).resolve() / "lib" for k in ("baseline", "candidate")}
    directory = BASE / datetime.now().strftime("startup-%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    print(directory, flush=True)
    run(args, directory, prefixes)


if __name__ == "__main__":
    main()
