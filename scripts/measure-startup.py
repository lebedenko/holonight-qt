# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Run from the source root after building. Redirect JSON lines into build/."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

def process_stats(root, config):
    libs = sorted({line.split("/")[-1] for line in (root / "maps").read_text().splitlines()
                   if "/libQt6" in line})
    rss = next(int(line.split()[1]) for line in (root / "status").read_text().splitlines()
               if line.startswith("VmRSS:"))
    watches = sum(f"ino:{config.stat().st_ino:x} " in fd.read_text() for fd in (root / "fdinfo").iterdir())
    return dict(libs=libs, rss_kib=rss, watches=watches)


if __name__ == "__main__":
    build = Path("build/dev").resolve()
    with tempfile.TemporaryDirectory(dir=build) as work:
        subprocess.run(["cmake", "--install", build, "--prefix", work], stdout=subprocess.DEVNULL, check=True)
        prefix = Path(work) / "lib/qt6"
        config = Path(work) / "appearance.toml"
        config.write_text('version = 2\n')
        for kind, packages in (("gui", ["Qt6Gui"]), ("widgets", ["Qt6Widgets"]),
                               ("quick", ["Qt6Quick"]), ("hybrid", ["Qt6Widgets", "Qt6Quick"])):
            flags = subprocess.check_output(["pkg-config", "--cflags", "--libs", *packages], text=True)
            binary = Path(work) / kind
            subprocess.run(["c++", "-std=c++23", "tests/startup_probe.cpp", *flags.split(), "-o", binary], check=True)
            cases = ["none", "Fusion", "auto"] if kind == "widgets" else ["auto"]
            for case in cases:
                env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_FATAL_WARNINGS="1",
                           QT_PLUGIN_PATH=str(prefix / "plugins"), QML_IMPORT_PATH=str(prefix / "qml"),
                           HOLONIGHT_APPEARANCE_FILE=str(config), QT_QUICK_CONTROLS_STYLE="",
                           QT_STYLE_OVERRIDE="Fusion" if case == "Fusion" else "",
                           QT_QPA_PLATFORMTHEME="" if case == "none" else "holonight")
                for _ in range(5):
                    with subprocess.Popen([binary], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
                        elapsed = int(proc.stdout.readline())
                        root = Path(f"/proc/{proc.pid}")
                        stats = process_stats(root, config)
                        proc.communicate(b"x")
                        assert proc.returncode == 0
                        print(json.dumps(dict(kind=kind, case=case, us=elapsed, **stats)))
