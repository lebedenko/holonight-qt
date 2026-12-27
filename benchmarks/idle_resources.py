# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""P5 idle work, isolated from desktop W7 and the startup benchmarks."""

import argparse
import json
import os
import platform
import subprocess
from datetime import datetime
from pathlib import Path

from idle_diagnostics import diagnostics, refresh
from idle_scheduler import setting
from probe import BASE


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    for name in ("smoke", "preflight", "diagnostics", "desktop", "refresh"):
        group.add_argument("--" + name, action="store_true")
    group.add_argument("--report", type=Path)
    parser.add_argument("--original", type=Path)
    args = parser.parse_args()
    if args.report:
        from idle_report import report

        return report(args.report)
    if args.refresh and not args.original:
        parser.error("--refresh requires --original")
    if args.original and not (args.desktop or args.refresh):
        parser.error("--original requires --desktop or --refresh")
    if (
        args.original
        and not (
            args.original / "lib/qt6/qml/Holonight/Core/libholonight_core_qml.so"
        ).is_file()
    ):
        parser.error("Missing original staged Core module")
    if os.geteuid() == 0:
        parser.error("Run as an unprivileged desktop user")
    root = BASE / datetime.now().strftime("idle-resources-%Y%m%d-%H%M%S-%f")
    root.mkdir(parents=True)
    print(root, flush=True)
    meta = dict(
        kernel=platform.release(),
        affinity=sorted(os.sched_getaffinity(0)),
        commit=subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip(),
        scheduler=setting(),
        mode=next(k for k, v in vars(args).items() if v is True),
    )

    def save():
        temp = root / "environment.tmp"
        temp.write_text(json.dumps(meta, indent=2))
        temp.replace(root / "environment.json")

    save()
    with (root / "samples.jsonl").open("w") as samples, (root / "rejected.jsonl").open(
        "w"
    ) as rejected:

        def write(row):
            print(json.dumps(row), file=samples, flush=True)

        try:
            if args.diagnostics or args.smoke:
                diagnostics(root, args.smoke, write)
            if args.refresh:
                refresh(root, args.original, write)
            elif not args.diagnostics:
                from idle_desktop import collect

                collect(root, args, meta, save, write, rejected)
            meta["completed"] = True
        except BaseException as error:
            meta["error"] = repr(error)
            raise
        finally:
            save()
            from idle_report import report

            report(root)


if __name__ == "__main__":
    main()
