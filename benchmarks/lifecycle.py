# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Installed P6 endurance runs on a disposable Wayland display."""

import argparse
import hashlib
import json
import math
import os
import shlex
import subprocess
import sys
import tempfile
from datetime import datetime
from pathlib import Path

from desktop import application, environment, plugins, receive
from desktop_report import APPS, validate_plugins
from idle_desktop import matched, schedule
from probe import BASE, PREFIX, memory, threads


def private_session():
    with tempfile.TemporaryDirectory(prefix="p6-") as name:
        home = Path(name)
        env = {
            k: v
            for k, v in os.environ.items()
            if k in ("PATH", "LANG", "USER", "LOGNAME")
        }
        env.update(
            HOME=name,
            XDG_RUNTIME_DIR=name,
            WLR_BACKENDS="headless",
            WLR_RENDERER="pixman",
            WLR_LIBINPUT_NO_DEVICES="1",
            QT_QUICK_BACKEND="software",
            P6_RUNTIME=name,
        )
        if "--diagnostics" in sys.argv:
            # Valgrind may need local loader symbols even in a private HOME.
            cache = Path(
                os.getenv("DEBUGINFOD_CACHE_PATH", BASE / "p6-debug")
            ).resolve()
            env.update(DEBUGINFOD_CACHE_PATH=str(cache), DEBUGINFOD_URLS=cache.as_uri())
        # Avoid activating desktop services (including the document portal's FUSE mount).
        bus = home / "bus.conf"
        bus.write_text(
            f"<busconfig><type>session</type><listen>unix:tmpdir={name}</listen>"
            '<auth>EXTERNAL</auth><policy context="default"><allow send_destination="*"/>'
            '<allow receive_sender="*"/><allow own="*"/></policy></busconfig>'
        )
        session = home / "session"
        session.write_text(
            "#!/bin/sh\nset -e\nwlr-randr --output HEADLESS-1 --custom-mode 2400x1620@60Hz --scale 1.5\n"
            + shlex.join([sys.executable, *sys.argv])
            + '\ntouch "$XDG_RUNTIME_DIR/success"\n'
        )
        session.chmod(0o700)
        subprocess.run(
            [
                "dbus-run-session",
                f"--config-file={bus}",
                "--",
                "labwc",
                "-C",
                name,
                "-S",
                str(session),
            ],
            env=env,
            check=True,
        )
        if not (home / "success").exists():
            raise RuntimeError("Private session did not complete")


def fingerprint(prefix):
    digest = hashlib.sha256()
    for path in sorted(prefix.parent.rglob("*")):
        if path.is_file():
            digest.update(str(path.relative_to(prefix.parent)).encode())
            digest.update(hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def resources(root):
    data = memory(root, breakdown=True)
    files = list((root / "fdinfo").iterdir())
    watches = [
        line
        for f in files
        for line in f.read_text().splitlines()
        if line.startswith("inotify wd:")
    ]
    workers = threads(root)
    return dict(
        data,
        descriptors=len(files),
        watches=len(watches),
        watch_ids=watches,
        inotify=sum("inotify" in os.readlink(root / "fd" / f.name) for f in files),
        threads=len(workers),
        workers={k: v[2] for k, v in workers.items()},
    )


def checkpoints(count):
    return sorted(
        {
            n
            for n in (0, 1, 5, 10, 25, 50, 75, 100, 150, 200, 250, 375, 500, 750, 1000)
            if n < count
        }
        | {count}
    )


def expected(app):
    if app == "widgets":
        return "tab-1 tab-2 tab-3 tab-4 tab-0 menu dismiss tab-3 dialog tab-0".split()
    if app == "gallery":
        return "page-1 page-2 page-3 page-4 page-5 page-0 palette dismiss".split()
    return "page-1 page-2 page-3 page-4 page-0 window popup dismiss close".split()


def validate(row):
    count = row["count"]
    points = row["points"]
    if [(p["cycle"], p["idle"]) for p in points] != [
        (n, 0) for n in checkpoints(count)
    ] + [(count, 1), (count, 5)]:
        raise ValueError("Incomplete checkpoints")
    for p in points:
        for key in (
            "objects",
            "windows",
            "hidden",
            "threads",
            "descriptors",
            "watches",
            "inotify",
            "private_kib",
            "private_clean_kib",
            "private_dirty_kib",
            "anonymous_kib",
            "pss_kib",
            "rss_kib",
        ):
            if type(p.get(key)) is not int or p[key] < 0:
                raise ValueError("Invalid " + key)
        if (
            not min(p["objects"], p["windows"], p["threads"], p["private_kib"])
            or p["hidden"] != p["windows"] - 1
        ):
            raise ValueError("Invalid resting state")
    if len(row["steps"]) != count:
        raise ValueError("Incomplete cycles")
    for step in row["steps"]:
        if [a["action"] for a in step] != expected(row["app"]):
            raise ValueError("Unexpected actions")
        for a in step:
            for key in ("ms", "cpu_ms"):
                if not math.isfinite(a[key]) or a[key] < 0:
                    raise ValueError("Invalid timing")
    if (
        not row.get("qt")
        or not math.isfinite(row["hz"])
        or abs(row["hz"] - 60) > 0.1
        or not (0 < row["width"] <= 1600 and 0 < row["height"] <= 1080)
        or not math.isfinite(row["first"] - row["launch"])
        or row["first"] <= row["launch"]
        or row["dpr"] != 1.5
        or row["platform"] != "wayland"
        or row["screen"] != "HEADLESS-1"
        or row["renderer"] != ("raster" if row["app"] == "widgets" else "software")
        or row["style"].lower()
        != ("holonight" if row["integration"] == "C" else "fusion")
        or row["exit"] != 0
    ):
        raise ValueError(
            f"Unexpected runtime {row['style']} {row['renderer']} {row['screen']} {row['dpr']}"
        )


def observe(directory, prefix, row, *, owners=False, massif=None):
    case = row["integration"]
    app = row["app"]
    env = environment(directory, case, None)
    for key in ("QT_PLUGIN_PATH", "QML_IMPORT_PATH", "LD_LIBRARY_PATH"):
        env[key] = env[key].replace(str(PREFIX), str(prefix))
    env["P6_POINTS"] = ",".join(map(str, checkpoints(row["count"])))
    if owners:
        env["P6_OWNERS"] = "1"
    row.update(scenario="P6", points=[], steps=[])
    wrapper = ()
    if massif:
        wrapper = (
            "valgrind",
            "--tool=massif",
            "--depth=40",
            "--threshold=0.2",
            f"--massif-out-file={massif}.history",
        )
    with application(app, env, row, prefix, wrapper=wrapper) as (proc, root, launch):
        while True:
            data = receive(proc, 180 if wrapper else 30)
            if "cycle" in data:
                if data["cycle"] != len(row["steps"]):
                    raise ValueError("Misplaced checkpoint")
                if massif and not data["idle"]:
                    path = massif.with_suffix("." + str(data["cycle"]))
                    subprocess.run(
                        ["vgdb", f"--pid={proc.pid}", "detailed_snapshot", path],
                        env=env,
                        timeout=60,
                        check=True,
                    )
                    data["heap_bytes"] = next(
                        int(line.split("=")[1])
                        for line in path.read_text().splitlines()
                        if line.startswith("mem_heap_B=")
                    )
                row["points"].append(data | resources(root))
            elif "step" in data:
                if data["step"] != len(row["steps"]) + 1:
                    raise ValueError("Misordered step")
                row["steps"].append(data["actions"])
            else:
                row.update(data, plugins=plugins(root), launch=launch)
                validate_plugins(row["plugins"], prefix, app, case)
            proc.stdin.write(b"+")
            proc.stdin.flush()
            if "first" in data:
                break
        row["exit"] = proc.wait(timeout=120 if wrapper else 10)
    validate(row)


def collect(directory, mode, original, apps, extended=False):
    prefixes = {"C": PREFIX}
    if original:
        prefixes["O"] = original.resolve() / "lib"
        if prefixes["O"] == PREFIX or not (original / "bin/holonight_demo").is_file():
            raise ValueError("Expected separate installed original")
    groups = schedule(bool(original))
    count = {"smoke": 1, "preflight": 2, "extended": 1000}.get(mode, 250)
    if extended:
        count = 1000
    if count < 250:
        groups = groups[:1]
    meta = dict(
        mode=mode,
        apps=list(apps),
        schedule=groups,
        count=count,
        commit=subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
        display=subprocess.check_output(["wlr-randr"], text=True),
        renderer="pixman",
        scheme="holonight-dark",
        shape_scale=1,
        prefixes={k: str(p) for k, p in prefixes.items()},
        fingerprints={k: fingerprint(p) for k, p in prefixes.items()},
    )
    (directory / "metadata.json").write_text(json.dumps(meta, indent=2))
    with (directory / "raw.jsonl").open("w") as raw, (
        directory / "rejected.jsonl"
    ).open("w") as rejected:

        def save(row):
            print(json.dumps(row), file=raw, flush=True)
            print(
                row["app"],
                row["pass_id"],
                row["round"],
                row["case"],
                row["points"][-1]["private_kib"],
                flush=True,
            )

        for app in apps:
            for integration in ("ABC" if original else [None]):

                def run(p, i, attempt, order, rows):
                    for case in order:
                        row = dict(
                            app=app,
                            pass_id=p,
                            round=i,
                            attempt=attempt,
                            case=case,
                            integration=integration or case,
                            count=count,
                        )
                        rows.append(row)
                        with tempfile.TemporaryDirectory(dir=directory) as tmp:
                            observe(Path(tmp), prefixes[case if original else "C"], row)

                matched(groups, run, save, rejected)


def main():
    parser = argparse.ArgumentParser()
    modes = parser.add_mutually_exclusive_group(required=True)
    for name in ("smoke", "preflight", "baseline", "diagnostics"):
        modes.add_argument("--" + name, action="store_true")
    for name in ("extended", "original", "report"):
        modes.add_argument("--" + name, type=Path)
    parser.add_argument(
        "--long",
        action="store_true",
        help="Validate a confirmed candidate at 1000 cycles",
    )
    args = parser.parse_args()
    if args.long and not args.original:
        parser.error("--long requires --original")
    if args.report:
        if (args.report / "diagnostics.jsonl").exists():
            from lifecycle_diagnostics import diagnostic_report

            return diagnostic_report(args.report)
        from lifecycle_report import regenerate

        return regenerate(args.report)
    if not os.getenv("P6_RUNTIME"):
        return private_session()
    if (
        os.environ["P6_RUNTIME"] != os.getenv("XDG_RUNTIME_DIR")
        or os.getenv("WLR_BACKENDS") != "headless"
        or os.getenv("WLR_RENDERER") != "pixman"
        or os.getenv("QT_QUICK_BACKEND") != "software"
        or not os.getenv("WAYLAND_DISPLAY")
    ):
        raise RuntimeError("Expected private headless session")
    mode = next(k for k, v in vars(args).items() if v)
    directory = BASE / datetime.now().strftime(
        "lifecycle-" + mode + "-%Y%m%d-%H%M%S-%f"
    )
    directory.mkdir()
    print(directory, flush=True)
    apps = list(APPS)
    if args.extended:
        source = json.loads((args.extended / "metadata.json").read_text())
        if source["mode"] != "baseline" or source["fingerprints"]["C"] != fingerprint(
            PREFIX
        ):
            raise ValueError("Expected matching baseline installation")
        from lifecycle_report import regenerate

        apps = regenerate(args.extended)["extend"]
        if not apps:
            raise ValueError("No flagged applications")
    if args.diagnostics:
        from lifecycle_diagnostics import diagnose

        return diagnose(directory)
    collect(directory, mode, args.original, apps, args.long)
    from lifecycle_report import regenerate

    regenerate(directory)


if __name__ == "__main__":
    main()
