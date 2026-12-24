# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Measure isolated and concurrent installed examples on a quiet Hyprland desktop."""

import argparse
import hashlib
import json
import os
import subprocess
import time
from contextlib import ExitStack
from datetime import datetime
from pathlib import Path

import desktop
from desktop_report import APPS, CASES, metrics
from footprint_report import (
    interaction_jobs,
    origins,
    parse,
    regenerate,
    schedule,
    validate_inventory,
)
from probe import BASE, BUILD, PREFIX
from run import metadata


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def inventory(prefix):
    files = {}
    for folder in ("bin", "lib"):
        for path in sorted((prefix / folder).rglob("*")):
            if not path.is_file() or (folder == "lib" and ".so" not in path.name):
                continue
            if not path.resolve().is_relative_to(prefix):
                raise ValueError(f"Outside staged prefix: {path}")
            files[str(path.relative_to(prefix))] = hashlib.sha256(
                path.read_bytes()
            ).hexdigest()
    if not all("bin/holonight_" + app in files for app in APPS.values()):
        raise ValueError("Incomplete application installation")
    return files


def hypr(command):
    return json.loads(subprocess.check_output(["hyprctl", "-j", command], timeout=3))


def environment(native):
    power = {}
    for path in (
        "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor",
        "/sys/devices/system/cpu/cpu0/cpufreq/energy_performance_preference",
        "/sys/firmware/acpi/platform_profile",
    ):
        if Path(path).exists():
            power[Path(path).name] = Path(path).read_text().strip()
    outputs = (
        [
            {
                k: m[k]
                for k in (
                    "id",
                    "name",
                    "width",
                    "height",
                    "scale",
                    "refreshRate",
                    "transform",
                )
            }
            for m in hypr("monitors")
        ]
        if native
        else []
    )
    return {
        "outputs": outputs,
        "affinity": sorted(os.sched_getaffinity(0)),
        "power": power,
    }


def window(pid, outputs, clients):
    if not outputs:
        return {}
    matches = [
        c for c in clients if c["pid"] == pid and c["mapped"] and not c["hidden"]
    ]
    if len(matches) != 1 or matches[0]["xwayland"] or min(matches[0]["size"]) <= 0:
        raise ValueError(f"Expected one visible Wayland window for {pid}")
    c = matches[0]
    monitor = next(m for m in outputs if m["id"] == c["monitor"])
    return {
        "output": monitor["name"],
        "at": c["at"],
        "size": c["size"],
        "scale": monitor["scale"],
    }


def snapshot(processes, outputs, prefix, job, files):
    totals = {
        app: parse((root / "smaps_rollup").read_text())[0]
        for app, (_, root, _) in processes.items()
    }
    records = {
        app: parse((root / "smaps").read_text(errors="surrogateescape"))
        for app, (_, root, _) in processes.items()
    }
    clients = hypr("clients") if outputs else []
    members = {}
    for app, (proc, root, _) in processes.items():
        if proc.poll() is not None or (
            root / "exe"
        ).resolve() != prefix.parent / "bin" / ("holonight_" + APPS[app]):
            raise RuntimeError(f"Unexpected application or process exit: {app}")
        paths = desktop.plugins(root)
        origins(paths, prefix, app, job["case"], files)
        members[app] = {
            "pid": proc.pid,
            "window": window(proc.pid, outputs, clients),
            "plugins": paths,
            "total": totals[app],
        }
    return members, records


def observe(job, env, meta, files):
    prefix = Path(meta["prefixes"][job["build"]])
    outputs = meta["environment"]["outputs"]
    apps = APPS if job["scope"] == "group" else [job["scope"]]
    with ExitStack() as stack:
        processes = {}
        for app in apps:
            processes[app] = stack.enter_context(
                desktop.application(app, env, prefix=prefix)
            )
            if outputs:
                proc, _, launch = processes[app]
                desktop.mapped(proc, launch)
        time.sleep(1 if meta["smoke"] else 10)
        settled, first = snapshot(processes, outputs, prefix, job, files)
        before = {a: desktop.counters(root) for a, (_, root, _) in processes.items()}
        time.sleep(1 if meta["smoke"] else 60)
        after = {a: desktop.counters(root) for a, (_, root, _) in processes.items()}
        idle, last = snapshot(processes, outputs, prefix, job, files)
        for app in apps:
            idle[app].update(desktop.rates(before[app], after[app]))
    return {"settled": settled, "idle": idle}, {"settled": first, "idle": last}


def launch_env(directory, build, case, scale, prefix):
    root = directory / build / case
    root.mkdir(parents=True)
    env = desktop.environment(root, case, scale)
    for k in ("QT_PLUGIN_PATH", "QML_IMPORT_PATH", "LD_LIBRARY_PATH"):
        env[k] = env[k].replace(str(PREFIX), str(prefix))
    return env


def calibrate(directory, meta, envs, files):
    displays = {}
    with (directory / "diagnostics" / "display.jsonl").open("x") as log:
        for (build, case), env in envs.items():
            prefix = meta["prefixes"][build]
            for app in APPS:
                job = {"app": app, "case": case, "scenario": "W1", "count": 1}
                row = desktop.collect(job, env, Path(prefix))
                print(json.dumps(dict(row, build=build)), file=log, flush=True)
                metrics(row, dict(meta, prefix=prefix))
                for item in (row, row["plain"]):
                    origins(item["plugins"], prefix, app, case, files[build])
                display = {k: row[k] for k in ("screen", "dpr", "hz", "renderer")}
                if display != displays.setdefault(app, display):
                    raise ValueError("Incompatible display or renderer")
    meta["displays"] = displays
    write(directory / "metadata.json", meta)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--smoke", action="store_true")
    mode.add_argument("--diagnostics", action="store_true")
    mode.add_argument("--report", type=Path)
    parser.add_argument("--scale", type=float)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument(
        "--changed",
        action="append",
        default=[],
        help="Expected changed library relative to prefix (repeatable)",
    )
    args = parser.parse_args()
    if bool(args.baseline) != bool(args.candidate) or (
        args.changed and not args.baseline
    ):
        parser.error("--baseline and --candidate are required together")
    if args.scale is not None and not (args.smoke and 0 < args.scale <= 4):
        parser.error("Scale requires smoke and a value in (0,4]")
    if args.report:
        return regenerate(args.report)
    matched = bool(args.baseline)
    prefixes = {"reference": PREFIX}
    if matched:
        prefixes = {
            "baseline": args.baseline.resolve() / "lib",
            "candidate": args.candidate.resolve() / "lib",
        }
        if args.diagnostics or prefixes["baseline"] == prefixes["candidate"]:
            parser.error(
                "Use independent prefixes for comparison and run diagnostics separately"
            )
    directory = BASE / datetime.now().strftime("footprint-%Y%m%d-%H%M%S-%f")
    directory.mkdir(mode=0o700)
    print(directory, flush=True)
    (directory / "diagnostics").mkdir()
    native = args.scale is None
    metadata(directory, BUILD, args.smoke, native, False)
    meta = json.loads((directory / "metadata.json").read_text())
    meta.update(
        matched=matched,
        changed=args.changed,
        platform="wayland" if native else "offscreen",
        compositor=os.getenv("XDG_CURRENT_DESKTOP"),
        wayland_display=os.getenv("WAYLAND_DISPLAY"),
        scale=args.scale,
        prefixes={k: str(p) for k, p in prefixes.items()},
        environment=environment(native),
    )
    write(directory / "metadata.json", meta)
    files = {k: inventory(p.parent) for k, p in prefixes.items()}
    write(directory / "inventory.json", files)
    validate_inventory(files, args.changed)
    envs = {
        (build, case): launch_env(directory, build, case, args.scale, p)
        for build, p in prefixes.items()
        for case in CASES
    }
    configs = {Path(env["HOLONIGHT_APPEARANCE_FILE"]) for env in envs.values()}
    contents = {path.read_bytes() for path in configs}
    if len(contents) != 1:
        raise ValueError("Mismatched appearance files")
    meta["appearance"] = contents.pop().decode()
    calibrate(directory, meta, envs, files)
    if args.diagnostics:
        from footprint_diagnostics import collect

        return collect(directory / "diagnostics", meta, envs)
    if matched and not args.smoke:
        with (
            (directory / "interactions.jsonl").open("x") as log,
            (directory / "diagnostics" / "rejected.jsonl").open("x") as failed,
        ):
            for job in interaction_jobs():
                label = job["build"]
                env = envs[label, "C"]
                try:
                    row = desktop.collect(job, env, prefixes[label])
                except desktop.InteractionError as error:
                    print(
                        json.dumps(dict(job, error=str(error))), file=failed, flush=True
                    )
                    row = desktop.collect(job, env, prefixes[label])
                print(json.dumps(row), file=log, flush=True)
                metrics(row, dict(meta, prefix=str(prefixes[label])))
    jobs = schedule(args.smoke, matched)
    write(directory / "schedule.json", jobs)
    with (
        (directory / "samples.jsonl").open("x") as samples,
        (directory / "mappings.jsonl").open("x") as mappings,
    ):
        for i, job in enumerate(jobs):
            env = envs[job["build"], job["case"]]
            row, details = observe(job, env, meta, files[job["build"]])
            state = environment(native)
            print(
                json.dumps(dict(row, id=i, job=job, environment=state)),
                file=samples,
                flush=True,
            )
            for phase, group in details.items():
                for app, records in group.items():
                    print(
                        json.dumps({"key": [i, phase, app], "records": records}),
                        file=mappings,
                        flush=True,
                    )
            path = Path(env["HOLONIGHT_APPEARANCE_FILE"])
            if path.read_text() != meta["appearance"] or path.stat().st_mode & 0o222:
                raise ValueError("Appearance changed")
            if state != meta["environment"]:
                raise ValueError("Environment changed")
            print(i + 1, len(jobs), job, flush=True)
    if files != {k: inventory(p.parent) for k, p in prefixes.items()}:
        raise ValueError("Installation changed")
    regenerate(directory)


if __name__ == "__main__":
    main()
