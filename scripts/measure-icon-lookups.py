#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

"""Verify resolver cache reuse and measure filesystem work under strace."""

import argparse
from dataclasses import dataclass
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time


@dataclass
class Counts:
    scans: int = 0
    metadata: int = 0
    artwork: int = 0


BEGIN = re.compile(r'^write\(1[^,]*, "BEGIN ([\w-]+)\\n"')
END = re.compile(r'^write\(1[^,]*, "END ')
FD_PATH = re.compile(r'^[a-z0-9_]+\(\d+<([^>]+)>')
OPEN_PATH = re.compile(r' = \d+<([^>]+)>$')
RESULT = re.compile(r' = (\d+)(?:<[^>]+>)?$')


def filesystem_counts(trace, roots, phased):
    counts = {"total": Counts()}
    current = None if phased else counts["total"]
    for line in trace.read_text().splitlines():
        if phased and (match := BEGIN.match(line)):
            current = counts[match[1]] = Counts()
            continue
        if phased and END.match(line):
            current = None
        if current is None or not (result := RESULT.search(line)):
            continue
        syscall = line.partition("(")[0]
        path_match = OPEN_PATH.search(line) if syscall in ("open", "openat") else FD_PATH.match(line)
        if not path_match:
            continue
        path = path_match[1]
        if not any(path == root or path.startswith(root + "/") for root in roots):
            continue
        if syscall == "getdents64" and result[1] == "0":
            current.scans += 1
        elif syscall in ("open", "openat") and "O_RDONLY" in line:
            if Path(path).name in ("index.theme", "icon-theme.cache"):
                current.metadata += 1
        elif syscall in ("read", "pread64") and result[1] != "0" and Path(path).suffix in (".svg", ".png", ".xpm"):
            current.artwork += 1
    return counts


def run_probe(binary, args, directory, workload=None):
    syscalls = directory / "syscalls.log"
    lookups = directory / "lookups.jsonl"
    env = {
        **os.environ,
        "QT_QPA_PLATFORM": "offscreen",
        "QT_QPA_PLATFORMTHEME": "",
        "QT_STYLE_OVERRIDE": "",
        "HOLONIGHT_ICON_TRACE": str(lookups),
    }
    # Each invocation has a fresh trace destination. The resolver runs on the main thread.
    command = [
        "strace", "-qq", "-y", "-s", "256", "-e",
        "trace=open,openat,getdents64,read,pread64,write",
        "-o", str(syscalls), str(binary.resolve()), *args,
    ]
    start = time.perf_counter()
    stdout = subprocess.run(command, input=workload, env=env, check=True, text=True, capture_output=True).stdout
    elapsed = (time.perf_counter() - start) * 1000
    events = [json.loads(line) for line in lookups.read_text().splitlines()]
    return stdout.splitlines(), events, syscalls, elapsed


def write_theme(directory, sizes):
    for index in range(len(sizes)):
        (directory / str(index)).mkdir(parents=True)
    metadata = "[Icon Theme]\nDirectories=" + ",".join(map(str, range(len(sizes)))) + "\n"
    metadata += "".join(f"[{index}]\nSize={size}\nType=Fixed\n" for index, size in enumerate(sizes))
    (directory / "index.theme").write_text(metadata)


def create_fixture(directory):
    root = directory / "icons"
    write_theme(root / "main", (24, 32, 48, 64))
    write_theme(root / "control", (24,))
    artwork = '<svg xmlns="http://www.w3.org/2000/svg"><rect width="24" height="24"/></svg>'
    for number in range(128):
        (root / "main" / str(number % 4) / f"icon{number}.svg").write_text(artwork)
    (root / "control/0/control.svg").write_text(artwork)

    return root


def measure_fixture(binary, directory, added):
    root = create_fixture(directory)
    output, events, trace, _ = run_probe(binary, ["--fixture", str(root), str(added)], directory)
    counts = filesystem_counts(trace, (str(root),), phased=True)
    expected = {
        "cold": (0, 1, Counts(4, 1, 1)),
        "new-name": (0, 1, Counts(0, 0, 1)),
        "new-size": (0, 1, Counts()),
        "new-dpr": (0, 1, Counts()),
        "warm-variants": (4, 0, Counts()),
        "prime": (2, 127, Counts(1, 1, 127)),
        "warm": (128, 0, Counts()),
        "first-replay": (0, 128, Counts(4, 0, 0)),
        "control": (1, 0, Counts()),
        "second-replay": (128, 0, Counts()),
        "added": (0, added, Counts(0, 0, added)),
    }
    offset = 0
    phases = []
    print(f"\nAdd {added} icon(s)")
    print("phase             hits  misses  scans  metadata opens  artwork reads      ms")
    for line in output:
        if not line.startswith("END "):
            continue
        _, phase, requests, elapsed = line.split()
        end = offset + int(requests)
        batch = events[offset:end]
        hits = sum(event["cached"] for event in batch)
        misses = len(batch) - hits
        offset = end
        phases.append(phase)
        fs = counts[phase]
        print(f"{phase:16} {hits:5} {misses:7} {fs.scans:6} {fs.metadata:15} {fs.artwork:14} {elapsed:>7}")
        if (hits, misses, fs) != expected[phase]:
            raise ValueError(f"{phase}: expected {expected[phase]}, got {(hits, misses, fs)}")
    if phases != list(expected) or offset != len(events):
        raise ValueError("Incomplete or unexpected phase and lookup records")


def compare_installed(binary, baseline, workload, themes, temporary):
    requests = workload.read_text()
    rows = requests.splitlines()
    roots = ("/usr/share/icons", "/usr/share/pixmaps")
    differences = 0
    print("\ntheme             variant   hits  misses  scans  metadata opens  artwork reads      ms")
    for theme in themes:
        results = []
        for variant, executable in (("baseline", baseline), ("updated", binary)):
            directory = Path(tempfile.mkdtemp(dir=temporary))
            paths, events, trace, elapsed = run_probe(executable, ["--installed", theme], directory, requests)
            if len(paths) != len(rows) or len(events) != len(rows):
                raise ValueError(f"{theme} {variant}: expected {len(rows)} paths and trace events")
            counts = filesystem_counts(trace, roots, phased=False)["total"]
            hits = sum(event["cached"] for event in events)
            print(f"{theme:17} {variant:8} {hits:5} {len(events) - hits:7} {counts.scans:6}"
                  f" {counts.metadata:15} {counts.artwork:14} {elapsed:7.1f}")
            results.append(paths)
        for request, before, after in zip(rows, *results, strict=True):
            if before != after:
                differences += 1
                print(f"{theme}\t{request}\t{before}\t{after}")
    print(f"{len(rows) * len(themes)} requests compared, {differences} path differences")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("probe", type=Path)
    parser.add_argument("--baseline", type=Path, help="baseline binary built from the same probe source")
    parser.add_argument("--workload", type=Path, help="installed-theme replay TSV with name, extent and DPR")
    parser.add_argument("--themes", nargs="+", default=["HoloNight", "HoloNight-Dark", "breeze-dark"])
    args = parser.parse_args()
    if bool(args.baseline) != bool(args.workload):
        parser.error("--baseline and --workload must be supplied together")
    try:
        with tempfile.TemporaryDirectory(prefix="holonight-icon-lookup-") as temporary:
            for added in (1, 32):
                directory = Path(temporary) / str(added)
                directory.mkdir()
                measure_fixture(args.probe, directory, added)
            if args.baseline:
                compare_installed(args.probe, args.baseline, args.workload, args.themes, temporary)
    except subprocess.CalledProcessError as error:
        parser.exit(1, error.stderr or str(error) + "\n")
    except (OSError, ValueError) as error:
        parser.exit(1, str(error) + "\n")


if __name__ == "__main__":
    main()
