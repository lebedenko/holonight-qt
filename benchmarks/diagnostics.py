# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import contextlib
import json
import os
import runpy
import shutil
import subprocess

from probe import BUILD, PREFIX


def icons(directory, count, output):
    helpers = runpy.run_path("scripts/measure-icon-lookups.py")
    binary = BUILD / "tests/holonight_icon_lookup_probe"
    env = dict(
        os.environ,
        QT_QPA_PLATFORM="offscreen",
        QT_QPA_PLATFORMTHEME="",
        QT_STYLE_OVERRIDE="",
        LD_LIBRARY_PATH=str(PREFIX),
    )
    env.pop("HOLONIGHT_ICON_TRACE", None)
    for added in (1, 32):
        for i in range(count):
            root = helpers["create_fixture"](directory / f"resolver-{added}-{i}")
            data = subprocess.check_output(
                [binary, "--fixture", root, str(added)], env=env, text=True
            )
            for line in data.splitlines():
                if line.startswith("END "):
                    _, phase, requests, ms = line.split()
                    print(
                        json.dumps(
                            {
                                "key": f"icons/resolver/{added}/{phase}",
                                "iteration": i,
                                "requests": int(requests),
                                "batch_ms": float(ms),
                            }
                        ),
                        file=output,
                    )
        trace = directory / f"trace-{added}"
        trace.mkdir()
        with (trace / "counts.txt").open("w") as log, contextlib.redirect_stdout(log):
            if not shutil.which("strace"):
                print("strace unavailable")
                continue
            try:
                helpers["measure_fixture"](binary, trace, added)
            except subprocess.CalledProcessError as exc:
                print("trace unavailable", exc.stderr)


def filesystem(directory, group, items, args):
    from probe import prepare

    counts = {}
    for kind, scene, style in items:
        key = f"{group}-{kind}-{scene}-{style}"
        if not shutil.which("strace"):
            counts[key] = "strace unavailable"
            break
        command, env, _ = prepare(
            directory, group, scene, style, kind, args.smoke, args.desktop
        )
        log = directory / (key + ".strace")
        traced = [
            "strace",
            "-f",
            "-qq",
            "-s",
            "256",
            "-e",
            "trace=%file,write",
            "-o",
            log,
            *command,
        ]
        process = subprocess.run(
            traced,
            check=False,
            input="x",
            text=True,
            capture_output=True,
            env=env,
            timeout=90,
        )
        if process.returncode:
            counts[key] = "unavailable " + process.stderr
            break
        lines = log.read_text(errors="replace").splitlines()
        files = 0
        for line in lines:
            if 'write(1, "idle' in line:
                files = 0
            elif 'write(1, "{' in line:
                break
            elif (
                "write(" not in line and " resumed>" not in line and "--- " not in line
            ):
                files += 1
        counts[key] = files
    (directory / (group + "-files.json")).write_text(json.dumps(counts, indent=2))
