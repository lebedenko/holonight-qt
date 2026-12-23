# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Matched discovery runs. Build with task perf:build before measurement."""

import argparse
import datetime
import hashlib
import itertools
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

from probe import (
    BASE,
    BUILD,
    PREFIX,
    SPLIT_KINDS,
    check_quick,
    line,
    memory,
    prepare,
    process_stats,
    qt_paths,
    validate_origins,
    validate_plugins,
    verify_dependencies,
)
from run import capture, metadata

QT = PREFIX / "qt6"
THEME = Path("platformthemes/libqholonight.so")
STYLE = Path("styles/libholonight.so")
VARIANTS = ("prodA", "prodB", "trial")
ORDERS = list(itertools.permutations(VARIANTS))
CASES = list(
    itertools.product(
        SPLIT_KINDS, ("Auto", "Explicit", "Fusion"), ("environment", "default")
    )
)
QUICK = ("quick", "hybrid", "late")


def ordered(i):
    # Rotate all 30 triples, alternating which installation starts a round.
    for index in range(len(CASES)):
        pos = (index + i) % len(CASES)
        for variant in ORDERS[(i + pos) % len(ORDERS)]:
            yield (*CASES[pos], variant)


def elf(path):
    info = subprocess.check_output(
        ["readelf", "-d", path], text=True, env=dict(os.environ, LC_ALL="C")
    )
    paths = re.findall(r"\((?:RUNPATH|RPATH)\).*?\[(.*?)\]", info)
    if paths != ["$ORIGIN/../../../"] or "(RPATH)" in info:
        raise RuntimeError(f"Unexpected runtime path for {path}: {paths}")
    return sorted(re.findall(r"\(NEEDED\).*?\[(.*?)\]", info))


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def inventory(root):
    expected = {THEME, STYLE, THEME.parent, STYLE.parent}
    entries = list(root.rglob("*"))
    if (
        root.is_symlink()
        or any(p.is_symlink() for p in entries)
        or {p.relative_to(root) for p in entries} != expected
    ):
        raise RuntimeError(f"Unexpected plugin inventory at {root}")
    return {str(p): digest(root / p) for p in (THEME, STYLE)}


def verify(root, experiment):
    baseline = inventory(root / "plugins")
    deps = elf(root / "plugins" / THEME)
    check_quick("production", deps, True)
    records = {}
    for name in VARIANTS:
        directory = root / name
        files = inventory(directory)
        expected = baseline.copy()
        if name == "trial":
            expected[str(THEME)] = digest(experiment)
        if files != expected or elf(directory / THEME) != deps:
            raise RuntimeError(f"Plugin identity or dependencies differ at {directory}")
        records[name] = {
            "path": str(directory),
            "sha256": files,
            "needed": deps,
            "runpath": "$ORIGIN/../../../",
        }
    return records


def stage(directory):
    verify_dependencies(directory, discovery=True)
    experiment = BUILD / "benchmarks/matched/lib/qt6/plugins" / THEME
    for name in VARIANTS:
        for item in (THEME, STYLE):
            target = QT / name / item
            target.parent.mkdir(parents=True, exist_ok=True)
            source = (
                experiment
                if name == "trial" and item == THEME
                else QT / "plugins" / item
            )
            if (
                target.is_symlink()
                or target.parent.is_symlink()
                or target.parent.parent.is_symlink()
            ):
                raise RuntimeError(target)
            shutil.copy2(source, target)
    (directory / "plugins.json").write_text(
        json.dumps(verify(QT, experiment), indent=2)
    )


def setup(directory, kind, selection, layout, variant, desktop):
    cmd, env, config = prepare(
        directory,
        "platform-discovery",
        layout,
        "production" + selection,
        kind,
        False,
        desktop,
    )
    env.update(
        QT_PLUGIN_PATH=str(QT / variant),
        PERF_MATCHED="1",
        PERF_DISCOVERY_PLUGIN=str(QT / variant / THEME),
    )
    if desktop:
        env["QT_QPA_PLATFORM"] = "wayland"
    return cmd, env, config


def origins(result, kind, selection, variant, libs):
    expected = {QT / variant / THEME}
    if selection != "Fusion":
        if kind in ("widgets", "hybrid"):
            expected.add(QT / variant / STYLE)
        if kind in QUICK:
            module = QT / "qml/Holonight"
            expected.update(
                module / p
                for p in (
                    "libholonight_qml.so",
                    "Core/libholonight_core_qml.so",
                    "impl/libholonight_impl_qml.so",
                )
            )
    mapped = {
        Path(p)
        for p in result["plugins"]
        if "/styles/" in p or "/platformthemes/" in p or p.endswith("_qml.so")
    }
    if mapped != expected:
        raise RuntimeError(f"Unexpected mappings: {mapped ^ expected}")
    if not result["qt_paths"] or any(
        Path(p).parent != libs for p in result["qt_paths"]
    ):
        raise RuntimeError(result["qt_paths"])
    check_quick(variant, result["libs"], True)
    if kind in QUICK:
        validate_origins(result, "Fusion" if selection == "Fusion" else "Holonight")


def sample(
    directory,
    kind,
    selection,
    layout,
    variant,
    desktop,
    libs,
    *,
    prefix=(),
    diagnose=False,
    verify_mask=False,
):
    cmd, env, config = setup(directory, kind, selection, layout, variant, desktop)
    cmd = [*prefix, *cmd]
    if diagnose:
        cmd.append("--scheduling")
    with subprocess.Popen(
        cmd, env=env, text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE
    ) as proc:
        try:
            root = Path(f"/proc/{proc.pid}")
            result = json.loads(line(proc))
            if verify_mask:
                result["effective"] = sorted(os.sched_getaffinity(proc.pid))
                for thread in (root / "task").iterdir():
                    try:
                        mask = os.sched_getaffinity(int(thread.name))
                    except ProcessLookupError:
                        continue
                    if mask != set(result["effective"]):
                        raise RuntimeError(
                            f"Unexpected thread affinity {thread}: {mask}"
                        )
            result.update(memory(root), qt_paths=qt_paths(root))
            result.update(process_stats(root, config))
            validate_plugins(
                root,
                result,
                "production" + selection,
                kind,
                layout,
                theme=QT / variant / THEME,
            )
            origins(result, kind, selection, variant, libs)
            if result["platform"] != env["QT_QPA_PLATFORM"] or result["watches"] > 1:
                raise RuntimeError(result)
            result["decision"] = "engine" if selection == "Auto" else "explicit"
            if variant == "trial":
                proc.stdin.write("d")
                proc.stdin.flush()
                result["decision"] = line(proc)
                if result["decision"] != (
                    "enginefree" if selection == "Auto" else "explicit"
                ):
                    raise RuntimeError(result)
            proc.communicate(None if variant == "trial" else "x", timeout=10)
            if proc.returncode:
                raise RuntimeError(cmd)
            return result
        finally:
            if proc.poll() is None:
                proc.kill()


def measure(directory, desktop, smoke):
    metadata(directory, BUILD, smoke, desktop, False)
    stage(directory)
    libs = Path(
        subprocess.check_output(
            ["qmake6", "-query", "QT_INSTALL_LIBS"], text=True
        ).strip()
    ).resolve()
    system = {
        "monitors": capture("hyprctl", "-j", "monitors"),
        "qt_libs": str(libs),
        "load": [],
    }
    with (directory / "samples.jsonl").open("w") as stream:
        for i in range(1 if smoke else 30):
            system["load"].append(os.getloadavg())
            (directory / "system.json").write_text(json.dumps(system, indent=2))
            for kind, selection, layout, variant in ordered(i):
                result = sample(
                    directory, kind, selection, layout, variant, desktop, libs
                )
                print(
                    json.dumps(
                        dict(
                            case=[kind, selection, layout],
                            variant=variant,
                            iteration=i,
                            **result,
                        )
                    ),
                    file=stream,
                    flush=True,
                )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--desktop", action="store_true")
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--diagnostics", action="store_true")
    parser.add_argument(
        "--study",
        action="store_true",
        help="Run both backends twice and repeat unstable controls once",
    )
    args = parser.parse_args()
    if args.study and (args.smoke or args.desktop or args.diagnostics):
        parser.error(
            "--study runs both backends in full and requires a separate diagnostic invocation"
        )
    if args.smoke and args.diagnostics:
        parser.error("--diagnostics uses a separate targeted matrix")
    directory = BASE / datetime.datetime.now().strftime("matched-%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    print(directory, flush=True)
    if args.study:
        from matched_report import assess, report

        for backend in ("offscreen", "wayland"):
            for attempt in range(2):
                passes = []
                for n in (1, 2):
                    path = directory / f"{backend}-{attempt + 1}-{n}"
                    path.mkdir()
                    print(path, flush=True)
                    measure(path, backend == "wayland", False)
                    passes.append(report(path))
                findings = assess(*passes)
                (directory / f"{backend}-{attempt + 1}.json").write_text(
                    json.dumps(findings, indent=2)
                )
                if not findings["inconclusive"]:
                    break
        return
    if args.diagnostics:
        from matched_diagnostics import diagnose

        stage(directory)
        diagnose(directory, args.desktop)
        return
    measure(directory, args.desktop, args.smoke)
    from matched_report import report

    report(directory)


if __name__ == "__main__":
    main()
