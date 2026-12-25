# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Paired P2 construction and lifecycle study."""

import argparse
import hashlib
import json
import math
import statistics
import subprocess
from collections import defaultdict
from datetime import datetime
from pathlib import Path

import desktop
from application_startup import cache_env, machine, output, staged_files
from creation_fixtures import GRID, POPUPS, PROBE, SCENES, diagnose, fixtures
from desktop_report import difference, distribution
from footprint import launch_env, write
from footprint_report import BUILDS, origins, validate_inventory
from probe import BASE, BUILD
from run import metadata


def schedule(smoke, scenes):
    for turn in range(1 if smoke else 2):
        for scene in scenes:
            for case in "CB":
                for index in range(-1, 1 if smoke else 20):
                    for build in BUILDS[::-1] if (turn + index) % 2 else BUILDS:
                        yield dict(turn=turn + 1, scene=scene, case=case, index=index, build=build)


def cache_path(root, job):
    return root / "cache" / str(job["turn"]) / job["build"] / job["case"] / job["scene"]


def sample(meta, row):
    build, scene, case = row["build"], row["scene"], row["case"]
    origins(row["plugins"], meta["prefixes"][build], "quick", case, meta["files"][build])
    if row["qt"] != meta["qt"]:
        raise ValueError("Qt runtime differs from build")
    if (row["qt"] != "6.12.1" or row["platform"] != meta["platform"] or row["scale"] != meta["scale"]
            or row["style"] != ("Holonight" if case == "C" else "Fusion")):
        raise ValueError("Unexpected Qt, platform, scale or style")
    if meta["platform"] == "offscreen" and row["renderer"] != "software":
        raise ValueError("Expected software rendering")
    if meta["platform"] == "wayland" and (
            row["screen"] != meta["output"]["name"] or "GTX 1660 SUPER" not in row["renderer"]
            or not math.isclose(row["hz"], meta["output"]["refresh"], abs_tol=.05)):
        raise ValueError("Unexpected display or renderer")
    cycles = row["cycles"]
    if (len(cycles) != (2 if meta["smoke"] else 25)
            or not row["ready_us"] > row["first_us"] > row["engine_us"] + row["compile_us"] + cycles[0]["create_us"]):
        raise ValueError("Incomplete observation")
    controls = 100 if scene in GRID else 0
    controls = {"mixed": 7, "shared": 200, "buttons1000": 1000}.get(scene, controls)
    images = 100 if scene in ("shared", "tool", "sync", "async", "named", "namedAsync", "listIcon", "delegateIcon") else 0
    deferred = 100 if scene in ("async", "namedAsync") else 0
    fields = ["create_us", "create_cpu_us", "destroy_us", "drain_us"]
    if scene in POPUPS:
        fields.extend(["open_us", "reopen_us"])
    for i, cycle in enumerate(cycles):
        if (not cycle["destroyed"] or cycle["items"] < 1 or cycle["controls"] != controls
                or cycle["images"] != (11 if scene == "mixed" else images)
                or cycle["deferred"] != deferred or not int(cycle["images"] > 0) <= cycle["distinct"] <= cycle["images"]
                or cycle["remaining"] < 0 or (scene.startswith("named") and cycle["distinct"] < 10)
                or any(not math.isfinite(cycle[k]) or cycle[k] <= 0 for k in fields)):
            raise ValueError(f"Invalid cycle {i}: {cycle}")
    metrics = {k: row[k] for k in ("engine_us", "compile_us", "first_us", "ready_us", "cpu_us")}
    metrics.update({k: cycles[0][k] for k in fields})
    metrics.update({"repeat_" + k: statistics.median(c[k] for c in cycles[1:]) for k in fields})
    metrics.update({k: row["live"][k] for k in ("private_kib", "pss_kib")})
    metrics["items"] = cycles[0]["items"]
    for i in ([0] if meta["smoke"] else [0, 12, 24]):
        for key in ("private_kib", "pss_kib"):
            metrics[f"after{i + 1}_{key}"] = cycles[i]["retained"][key]
    if not all(math.isfinite(v) and v > 0 for v in metrics.values()):
        raise ValueError("Invalid timing or memory")
    return metrics


def regenerate(root):
    meta = json.loads((root / "metadata.json").read_text())
    if not meta.get("complete"):
        raise ValueError("Incomplete run")
    validate_inventory(meta["files"], meta["changed"])
    if set(meta["prefixes"]) != set(BUILDS) or len(set(meta["prefixes"].values())) != 2:
        raise ValueError("Expected two staged builds")
    if not meta["scenes"] or len(set(meta["scenes"])) != len(meta["scenes"]) or set(meta["scenes"]) - set(SCENES):
        raise ValueError("Invalid scene selection")
    groups = defaultdict(lambda: defaultdict(list))
    lifecycle = defaultdict(lambda: defaultdict(list))
    with (root / "samples.jsonl").open() as stream:
        for job, line in zip(schedule(meta["smoke"], meta["scenes"]), stream, strict=True):
            row = json.loads(line)
            if any(row[k] != v for k, v in job.items()):
                raise ValueError("Mismatched sample")
            metrics = sample(meta, row)
            if job["index"] >= 0:
                key = f"pass{row['turn']} {row['case']} {row['scene']}"
                groups[key][job["build"]].append(metrics)
                cycles = row["cycles"]
                if not meta["smoke"]:
                    growth = {"objects": cycles[-1]["remaining"] - cycles[0]["remaining"]}
                    for k in ("private_kib", "pss_kib"):
                        first, middle, end = (cycles[i]["retained"][k] for i in (0, 12, 24))
                        growth[k] = end - first
                        growth["late_" + k] = end - middle
                    lifecycle[key][job["build"]].append(growth)
    report = {}
    for key, group in groups.items():
        report[key] = {}
        for field in group["baseline"][0]:
            a, b = [[r[field] for r in group[k]] for k in BUILDS]
            pct = [100 * (x - y) / x for x, y in zip(a, b, strict=True)]
            report[key][field] = dict(baseline=distribution(a), candidate=distribution(b),
                                      improvement_pct=difference(pct, [0] * len(pct)))
    write(root / "report.json", report)
    growth = {}
    for key, group in lifecycle.items():
        growth[key] = {}
        for field in group["baseline"][0]:
            a, b = [[r[field] for r in group[k]] for k in BUILDS]
            growth[key][field] = dict(baseline=distribution(a), candidate=distribution(b),
                                      extra_growth=difference(b, a))
    write(root / "lifecycle.json", growth)


def observe(job, env, path, count):
    command = [PROBE, "creation", path, str(count)]
    with subprocess.Popen(command, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            row = desktop.receive(proc, 90)
            row.update(job, plugins=desktop.plugins(Path(f"/proc/{proc.pid}")))
            proc.communicate(b"+", timeout=10)
            if proc.returncode:
                raise RuntimeError("Probe failed")
            return row
        finally:
            if proc.poll() is None:
                proc.kill()


def run(args, root):
    native = args.scale is None
    metadata(root, BUILD, args.smoke, native, bool(args.diagnose))
    meta = json.loads((root / "metadata.json").read_text())
    prefixes = {k: getattr(args, k).resolve() / "lib" for k in BUILDS}
    fixtures(root)
    scenes = args.scene or SCENES

    def fingerprint():
        return dict(files={k: staged_files(p) for k, p in prefixes.items()},
                    hashes={p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                            for p in [PROBE, *sorted(root.glob("*.qml")), *sorted((root / "Fixture").rglob("*"))]
                            if p.is_file()}, **machine(native))

    if "PROFILE_QML_DEBUG:BOOL=OFF" not in meta["configuration"] or "CMAKE_BUILD_TYPE:STRING=RelWithDebInfo" not in meta["configuration"]:
        raise ValueError("Use the profile preset without QML debugging")
    state = fingerprint()
    validate_inventory(state["files"], args.changed)
    meta.update(state, prefixes={k: str(p) for k, p in prefixes.items()}, changed=args.changed,
                scenes=scenes, scale=args.scale or 1.25, platform="wayland" if native else "offscreen")
    write(root / "metadata.json", meta)
    envs = {(k, c): launch_env(root, k, c, args.scale, p) for k, p in prefixes.items() for c in "CB"}
    if args.diagnose:
        diagnose(root, cache_env(envs["baseline", "C"], root / "diagnostics"), args.diagnose)
        return
    with (root / "samples.jsonl").open("x") as stream:
        for job in schedule(args.smoke, scenes):
            row = job
            try:
                if native and job["index"] == -1 and output() != state["output"]:
                    raise ValueError("Display changed")
                env = cache_env(envs[job["build"], job["case"]], cache_path(root, job), job["index"] >= 0)
                env.pop("P2_CAPTURE", None)
                if args.scale and job["index"] == 0:
                    env["P2_CAPTURE"] = str(root / "{scene}-{case}-{build}.png".format(**job))
                row = observe(job, env, root / (job["scene"] + ".qml"), 2 if args.smoke else 25)
                sample(meta, row)
                print(json.dumps(row), file=stream, flush=True)
            except Exception as error:
                write(root / "rejected.json", dict(row, error=str(error)))
                raise
    if args.scale:
        for scene in scenes:
            for case in "CB":
                a, b = [(root / f"{scene}-{case}-{k}.png").read_bytes() for k in BUILDS]
                if a != b:
                    raise ValueError(f"Rendering differs for {scene} {case}")
    if state != fingerprint():
        raise ValueError("Machine, probes or installation changed")
    write(root / "metadata.json", dict(meta, complete=True))
    regenerate(root)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--scale", type=float, choices=[1, 1.25])
    parser.add_argument("--scene", choices=SCENES, action="append")
    parser.add_argument("--diagnose", choices=SCENES)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--candidate", type=Path)
    parser.add_argument("--changed", action="append", default=[])
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    if args.report:
        regenerate(args.report)
        return
    if args.scene and len(set(args.scene)) != len(args.scene):
        parser.error("Duplicate scene")
    if args.diagnose:
        args.scale = args.scale or 1.25
        args.candidate = args.baseline
    if not args.baseline or not args.candidate or (not args.diagnose and args.baseline.resolve() == args.candidate.resolve()):
        parser.error("Supply two independent installations or --diagnose SCENE with --baseline")
    if args.scale and not (args.smoke or args.diagnose):
        parser.error("Offscreen runs require --smoke")
    root = BASE / datetime.now().strftime("creation-%Y%m%d-%H%M%S-%f")
    root.mkdir(parents=True)
    print(root, flush=True)
    run(args, root)


if __name__ == "__main__":
    main()
