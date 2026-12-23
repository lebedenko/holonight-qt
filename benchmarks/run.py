# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Local profiling driver. Run from the component root."""

import argparse
import datetime
import json
import shutil
import subprocess
from pathlib import Path

import surfaces
from diagnostics import filesystem, icons
from fixtures import fixtures
from probe import (
    BASE,
    BUILD,
    DISCOVERY_CASES,
    PLATFORM_CASES,
    SCENES,
    SPLIT_CASES,
    SPLIT_KINDS,
    probe,
    verify_dependencies,
)


def capture(*cmd):
    if not shutil.which(cmd[0]):
        return "unavailable"
    return subprocess.run(
        cmd, check=False, text=True, capture_output=True
    ).stdout.strip()


def cases(group):
    if group == "startup":
        for kind in ["gui", "widgets", "quick", "hybrid"]:
            for style in ["none", "Fusion", "explicit", "auto"]:
                yield kind, "button", style
        for scene in ["empty", "gallery"]:
            yield "quick", scene, "auto"
    elif group == "platform":
        for kind in ("gui", "widgets", "quick", "hybrid"):
            for variant in PLATFORM_CASES:
                yield kind, "button", variant
    elif group == "platform-discovery":
        for scene in ("environment", "default"):
            for kind in SPLIT_KINDS:
                for variant in DISCOVERY_CASES:
                    yield kind, scene, variant
    elif group == "platform-split":
        for kind in SPLIT_KINDS:
            for variant in SPLIT_CASES:
                yield kind, "controls", variant
    elif group == "idle":
        for scene in SCENES:
            yield "quick", scene, "auto"
    elif group == "appearance":
        for scene in ["unchanged", "changed"]:
            yield "quick", scene, "explicit"
    elif group == "memory":
        for scene in ["buttons100", "popup"]:
            yield "quick", scene, "explicit"
    else:
        scenes = {
            "surfaces": surfaces.SCENES,
            "controls": [
                "buttons100",
                "buttons1000",
                "surface",
                "rectangle",
                "icon",
                "tool",
                "popup",
            ],
            "rendering": [
                "buttonsFocus",
                "list",
                "delegate",
                "resize",
                "surface",
                "rectangle",
            ],
            "icons": ["icon", "async"],
        }
        for scene in scenes[group]:
            for style in (
                ["Fusion", "explicit"]
                if scene.startswith("buttons") or scene == "popup"
                else ["explicit"]
            ):
                yield "quick", scene, style


def ordered(items, group, i):
    if group == "platform-discovery":
        # Rotate each installation independently, alternating which runs first.
        half = len(items) // 2
        blocks = [items[:half], items[half:]]
        offset = (i // 2 * 2) % half
        order = [item for b in blocks for item in b[offset:] + b[:offset]]
        return order[::-1] if i % 2 else order
    return items[i % len(items) :] + items[: i % len(items)]


def metadata(directory, build, smoke, desktop, trace):
    cpu = next(
        (
            line
            for line in Path("/proc/cpuinfo").read_text().splitlines()
            if line.startswith("model name")
        ),
        "unavailable",
    )
    meta = {
        "revision": capture("git", "rev-parse", "HEAD"),
        "dirty": capture("git", "status", "--short"),
        "cpu": cpu,
        "gpu": [l for l in capture("lspci").splitlines() if "VGA" in l or "3D" in l]
        or "unavailable",
        "smoke": smoke,
        "desktop": desktop,
        "build": build.name,
        "qt": capture("pkg-config", "--modversion", "Qt6Core"),
    }
    meta["configuration"] = [
        line
        for line in (build / "CMakeCache.txt").read_text().splitlines()
        if line.startswith(
            (
                "CMAKE_BUILD_TYPE:",
                "CMAKE_CXX_FLAGS_RELWITHDEBINFO:",
                "BUILD_",
                "PROFILE_QML_DEBUG:",
            )
        )
    ]
    meta["scheduler_wakeups"] = (
        "unavailable (dispatcher signals and scheduler timeslices recorded separately)"
    )
    meta["filesystem"] = (
        "separate strace pass" if trace else "unavailable (use --trace)"
    )

    (directory / "metadata.json").write_text(json.dumps(meta, indent=2))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("action")
    parser.add_argument("runs", nargs="*", type=Path)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--desktop", action="store_true")
    parser.add_argument("--trace", action="store_true")
    args = parser.parse_args()
    if args.action in ("compare", "report"):
        import report

        report.generate(args.runs, args.action == "compare")
        return
    directory = BASE / datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    fixtures(directory)
    print(directory, flush=True)
    metadata(directory, BUILD, args.smoke, args.desktop, args.trace)
    groups = (
        ["startup", "idle", "controls", "rendering", "memory", "icons", "appearance"]
        if args.action == "all"
        else [args.action]
    )
    with (directory / "samples.jsonl").open("w") as out:
        for group in groups:
            items = list(cases(group))
            print(group, flush=True)
            if group == "platform-discovery":
                verify_dependencies(directory, discovery=True)
            if group in ("platform", "platform-split"):
                verify_dependencies(directory, group == "platform-split")
            if group == "surfaces":
                surfaces.generate(directory)
                surfaces.verify_geometry(directory)
                surfaces.verify_counts(directory, args.smoke, args.desktop)
            if group == "icons":
                icons(directory, 1 if args.smoke else 5, out)
            for i in range(
                1
                if args.smoke
                else 30
                if group
                in ("startup", "platform", "platform-split", "platform-discovery")
                else 5
            ):
                for kind, scene, style in ordered(items, group, i):
                    result = probe(
                        directory, group, scene, style, kind, args.smoke, args.desktop
                    )
                    if group == "surfaces" and result["object_delta"]:
                        raise RuntimeError(result)
                    print(
                        json.dumps(
                            dict(
                                key=f"{group}/{kind}/{scene}/{style}",
                                iteration=i,
                                **result,
                            )
                        ),
                        file=out,
                        flush=True,
                    )
            if args.trace and group in (
                "startup",
                "platform",
                "platform-split",
                "platform-discovery",
                "idle",
            ):
                filesystem(directory, group, items, args)
    import report

    report.generate([directory], False)


if __name__ == "__main__":
    main()
