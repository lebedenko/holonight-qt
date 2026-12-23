# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Sequential matched probes with inherited and performance-core affinity."""

import argparse
import ctypes
import datetime
import errno
import json
import os
import shutil
from pathlib import Path

from matched import ORDERS, sample, stage
from probe import BASE, BUILD
from run import capture, metadata

CASES = [
    ("late", "Fusion", "environment"),
    ("widgets", "Fusion", "environment"),
    ("gui", "Fusion", "environment"),
    ("late", "Auto", "default"),
    ("quick", "Auto", "environment"),
    ("hybrid", "Auto", "default"),
]
MODES = ("unrestricted", "performance")
BACKENDS = ("offscreen", "wayland")


def cpus(value):
    result = set()
    for part in value.strip().split(","):
        start, _, end = part.partition("-")
        result.update(range(int(start), int(end or start) + 1))
    return result


def masks(permitted, path=Path("/sys/devices/cpu_core/cpus")):
    try:
        performance = cpus(path.read_text()) & permitted
    except (OSError, ValueError) as error:
        raise RuntimeError(f"Need Linux hybrid CPU topology at {path}") from error
    if not performance or performance == permitted:
        raise RuntimeError(
            "Allow both performance and efficiency CPUs in the parent affinity mask"
        )
    return dict(zip(MODES, (sorted(permitted), sorted(performance))))


def affinity_filter(path):
    # Mesa workers can reset inherited affinity. Lock only the pinned
    # child and its descendants before exec, leaving the driver untouched.
    try:
        lib = ctypes.CDLL("libseccomp.so.2")
    except OSError as error:
        raise RuntimeError("Install libseccomp to enforce worker affinity") from error
    lib.seccomp_init.restype = ctypes.c_void_p
    context = ctypes.c_void_p(lib.seccomp_init(0x7FFF0000))  # SCMP_ACT_ALLOW
    if not context:
        raise RuntimeError("Cannot initialize affinity filter")
    try:
        syscall = lib.seccomp_syscall_resolve_name(b"sched_setaffinity")
        deny = 0x00050000 | errno.EPERM  # SCMP_ACT_ERRNO
        if syscall < 0 or lib.seccomp_rule_add(context, deny, syscall, 0):
            raise RuntimeError("Cannot block worker affinity resets")
        with path.open("wb") as stream:
            if lib.seccomp_export_bpf(context, stream.fileno()):
                raise RuntimeError("Cannot export affinity filter")
    finally:
        lib.seccomp_release(context)


def topology(permitted):
    result = {}
    for cpu in permitted:
        root = Path(f"/sys/devices/system/cpu/cpu{cpu}")
        result[cpu] = {
            key: (root / key).read_text().strip() if (root / key).exists() else None
            for key in (
                "topology/core_id",
                "topology/physical_package_id",
                "topology/thread_siblings_list",
                "cpufreq/scaling_governor",
            )
        }
    return result


def ordered(i, offset):
    for position in range(len(CASES)):
        index = (position + i + offset) % len(CASES)
        modes = MODES if (i + offset) % 2 == 0 else MODES[::-1]
        for mode in modes:
            for variant in ORDERS[(i + index + offset) % len(ORDERS)]:
                yield CASES[index], mode, variant


def verify(row, expected, diagnostic):
    if row["effective"] != expected:
        raise RuntimeError(
            f"Expected CPUs {expected}, got {row['effective']}. Check taskset and cpuset restrictions"
        )
    if diagnostic:
        for key in ("schedule_start", "schedule_end"):
            if key not in row or row[key]["cpu"] not in expected:
                raise RuntimeError(
                    f"Invalid CPU at {key}. Rebuild probes with task perf:build"
                )


def measure(path, backend, offset, smoke, allowed):
    path.mkdir()
    print(path, flush=True)
    desktop = backend == "wayland"
    metadata(path, BUILD, smoke, desktop, False)
    stage(path)
    affinity_filter(path / "affinity.bpf")
    libs = Path(capture("qmake6", "-query", "QT_INSTALL_LIBS")).resolve()
    system = {
        "masks": allowed,
        "topology": topology(allowed[MODES[0]]),
        "monitors": capture("hyprctl", "-j", "monitors"),
        "load": [],
    }
    for name, rounds in (
        ("samples", range(-1, 1 if smoke else 30)),
        ("diagnostics", range(1 if smoke else 6)),
    ):
        diagnostic = name == "diagnostics"
        with (path / f"{name}.jsonl").open("w") as out:
            for i in rounds:
                system["load"].append([name, i, *os.getloadavg()])
                (path / "system.json").write_text(json.dumps(system, indent=2))
                for case, mode, variant in ordered(i, offset):
                    result = sample(
                        path,
                        *case,
                        variant,
                        desktop,
                        libs,
                        prefix=[
                            "taskset",
                            "-c",
                            ",".join(map(str, allowed[mode])),
                            "setpriv",
                            "--no-new-privs",
                            "--seccomp-filter",
                            path / "affinity.bpf",
                        ]
                        if mode == "performance"
                        else [],
                        diagnose=diagnostic,
                        verify_mask=True,
                    )
                    verify(result, allowed[mode], diagnostic)
                    print(
                        json.dumps(
                            dict(
                                case=case,
                                mode=mode,
                                variant=variant,
                                iteration=i,
                                **result,
                            )
                        ),
                        file=out,
                        flush=True,
                    )


def main():
    parser = argparse.ArgumentParser()
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--smoke", action="store_true")
    action.add_argument(
        "--report", type=Path, help="Regenerate reports from an affinity study"
    )
    action.add_argument(
        "--historical",
        type=Path,
        help="Analyze an existing matched study in a new directory",
    )
    args = parser.parse_args()
    root = args.report or BASE / datetime.datetime.now().strftime(
        "affinity-%Y%m%d-%H%M%S-%f"
    )
    if not args.report:
        root.mkdir(parents=True)
    print(root, flush=True)
    if not args.report and not args.historical:
        allowed = masks(os.sched_getaffinity(0))
        if (
            not shutil.which("setpriv")
            or not shutil.which("taskset")
            or not os.getenv("WAYLAND_DISPLAY")
        ):
            parser.error(
                "Run on an accessible Wayland desktop with util-linux taskset and setpriv installed"
            )
        for backend in BACKENDS:
            for offset in range(1 if args.smoke else 2):
                measure(
                    root / f"{backend}-{offset + 1}",
                    backend,
                    offset,
                    args.smoke,
                    allowed,
                )
        if args.smoke:
            return
    from affinity_report import report

    report(root, args.historical)


if __name__ == "__main__":
    main()
