# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Separate file, loader, QML and instruction diagnostics for W1."""

import re
import subprocess
from pathlib import Path

from desktop_report import APPS


def file_trace(path, env, prefix, app):
    env.update(DESKTOP_TRACE="1", QT_FORCE_STDERR_LOGGING="1", QT_DEBUG_PLUGINS="1",
               QML_IMPORT_TRACE="1", QT_LOGGING_RULES="qt.qml.import.debug=true",
               QT_MESSAGE_PATTERN="[%{time process}] %{message}", LD_DEBUG="statistics")
    binary = prefix.parent / "bin" / ("holonight_" + APPS[app])
    with (path / "dependencies.txt").open("w") as log:
        subprocess.run(["readelf", "-d", binary], stdout=log, check=True)
        subprocess.run(["ldd", binary], env=dict(env, LD_DEBUG=""), stdout=log, check=True)
    return ["strace", "-D", "-f", "-r", "-e", "trace=%file", "-o", path / "files.log"]


def verify_cache(path, hardware):
    trace = (path / "files.log").read_text()
    root = path / "probe"
    accesses = set()
    for name in re.findall(r'"(/[^"]+)"', trace):
        if any(k in name for k in ("/.cache/", "/GLCache/", "/qtpipelinecache-", "/qmlcache/")):
            if not Path(name).is_relative_to(root):
                raise ValueError(f"External cache access: {name}")
            accesses.add(name)
    if hardware and not all(any(k in p for p in accesses) for k in ("/GLCache/", "/qtpipelinecache-")):
        raise ValueError("No private NVIDIA or Qt pipeline cache evidence")
    (path / "cache-paths.txt").write_text("\n".join(sorted(accesses)) + "\n")
