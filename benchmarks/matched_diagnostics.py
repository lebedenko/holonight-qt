# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Separate diagnostic processes. No decision lookup or reference engine."""

import json
import re
import subprocess
from pathlib import Path

from matched import QT, THEME, VARIANTS, origins, setup
from probe import BUILD, line, process_stats, qt_paths, validate_plugins
from run import metadata

TARGETS = (
    ("quick", "Auto", "environment"),
    ("quick", "Auto", "default"),
    ("gui", "Explicit", "environment"),
    ("gui", "Fusion", "environment"),
    ("widgets", "Explicit", "default"),
)


def file_counts(log, root):
    files = scans = 0
    for entry in log.splitlines():
        if re.search(r'write\(1(?:<.*?>)?, "\{', entry):
            return {"files": files, "plugin_scans": scans}
        if " resumed>" in entry or "--- " in entry or "write(" in entry:
            continue
        if "getdents64(" in entry:
            if str(root) + "/" in entry and not entry.endswith("= 0"):
                scans += 1
        else:
            files += 1
    raise ValueError("Missing publication boundary")


def run_tool(directory, case, variant, desktop, tool, libs):
    kind, selection, layout = case
    cmd, env, config = setup(directory, *case, variant, desktop)
    if tool == "files":
        cmd = [
            "strace",
            "-f",
            "-qq",
            "-yy",
            "-s",
            "512",
            "-e",
            "trace=%file,getdents64,write",
            "-o",
            directory / "files.trace",
            *cmd,
        ]
    elif tool == "loader":
        env["LD_DEBUG"] = "statistics"
    elif tool == "callgrind":
        cmd = [
            "valgrind",
            "--tool=callgrind",
            f"--callgrind-out-file={directory}/callgrind.out",
            *cmd,
        ]
    elif tool == "perf":
        cmd = [
            "perf",
            "record",
            "-e",
            "cycles:u",
            "-F",
            "997",
            "--user-callchains",
            "--call-graph",
            "dwarf",
            "-o",
            directory / "perf.data",
            "--",
            *cmd,
        ]
    log = directory / (tool + ".log")
    with (
        log.open("w") as stderr,
        subprocess.Popen(
            cmd,
            env=env,
            text=True,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=stderr,
        ) as proc,
    ):
        try:
            result = json.loads(line(proc))
            pid = proc.pid
            if tool in ("files", "perf"):
                # strace and perf each launch one probe child.
                pid = int(Path(f"/proc/{pid}/task/{pid}/children").read_text().strip())
            root = Path(f"/proc/{pid}")
            result.update(process_stats(root, config), qt_paths=qt_paths(root))
            validate_plugins(
                root,
                result,
                "production" + selection,
                kind,
                layout,
                theme=QT / variant / THEME,
            )
            origins(result, kind, selection, variant, libs)
            (directory / (tool + ".json")).write_text(json.dumps(result, indent=2))
            proc.communicate("x", timeout=120)
            if proc.returncode:
                raise RuntimeError(log)
        finally:
            if proc.poll() is None:
                proc.kill()
    if tool == "files":
        return file_counts(
            (directory / "files.trace").read_text(errors="replace"), QT / variant
        )
    if tool == "loader":
        return {
            "relocations": int(
                re.findall(r"final number of relocations:\s*(\d+)", log.read_text())[-1]
            )
        }
    if tool == "callgrind":
        return {
            "instructions": int(
                re.search(
                    r"^summary: (\d+)",
                    (directory / "callgrind.out").read_text(),
                    re.MULTILINE,
                )[1]
            )
        }
    with (directory / "symbols.txt").open("w") as out:
        subprocess.run(
            [
                "perf",
                "report",
                "--stdio",
                "--no-children",
                "-g",
                "none",
                "-i",
                directory / "perf.data",
            ],
            stdout=out,
            check=True,
        )
    return {"samples": int(re.search(r"\((\d+) samples\)", log.read_text())[1])}


def diagnose(directory, desktop):
    metadata(directory, BUILD, False, desktop, True)
    libs = Path(
        subprocess.check_output(
            ["qmake6", "-query", "QT_INSTALL_LIBS"], text=True
        ).strip()
    ).resolve()
    counts = {}
    for case in TARGETS:
        for variant in VARIANTS:
            key = "-".join((*case, variant))
            path = directory / key
            path.mkdir()
            counts[key] = {}
            for tool in ("files", "loader", "perf", "callgrind"):
                try:
                    counts[key].update(
                        run_tool(path, case, variant, desktop, tool, libs)
                    )
                except (
                    OSError,
                    subprocess.SubprocessError,
                    TimeoutError,
                    IndexError,
                    TypeError,
                    RuntimeError,
                ) as error:
                    counts[key][tool + "_error"] = str(error)
                (directory / "counts.json").write_text(json.dumps(counts, indent=2))
            print(key, counts[key], flush=True)
    if any(k.endswith("_error") for row in counts.values() for k in row):
        raise RuntimeError(f"Incomplete diagnostics, see {directory}/counts.json")
