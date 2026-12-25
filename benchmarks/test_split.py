# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Fresh-process differential tests. Run from the source root after task perf:build."""

import datetime
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from probe import (
    BASE,
    BUILD,
    PREFIX,
    check_quick,
    line,
    prepare,
    qt_paths,
    validate_origins,
    verify_dependencies,
)

CONFIG = "[Controls]\nStyle=Holonight\n"
FUSION = "[Controls]\nStyle=Fusion\n"


def resource(directory, alias, contents):
    libexec = subprocess.check_output(
        ["pkg-config", "--variable=libexecdir", "Qt6Core"], text=True
    ).strip()
    (directory / "data").write_text(contents)
    source = directory / "app.qrc"
    source.write_text(
        f'<RCC><qresource prefix="/"><file alias="{alias}">data</file></qresource></RCC>'
    )
    target = directory / "app.rcc"
    subprocess.run(
        [Path(libexec) / "rcc", "--binary", source, "-o", target], check=True
    )
    return str(target)


def snapshot(proc):
    root = Path(f"/proc/{proc.pid}")
    paths = {
        entry.split(maxsplit=5)[-1]
        for entry in (root / "maps").read_text().splitlines()
    }
    return {
        "qt": qt_paths(root),
        "themes": sorted(
            p for p in paths if "/platformthemes/" in p and p.endswith(".so")
        ),
        "modules": sorted(
            p for p in paths if "/libholonight" in p and p.endswith("_qml.so")
        ),
    }


def inspect(command, env):
    with (
        tempfile.TemporaryFile(mode="w+") as log,
        subprocess.Popen(
            command,
            env=env,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=log,
            text=True,
        ) as proc,
    ):
        try:
            data = line(proc)
            before = None
            if data == "before":
                before = snapshot(proc)
                proc.stdin.write("x")
                proc.stdin.flush()
                data = line(proc)
            result = json.loads(data)
            result.update(mapped=snapshot(proc), startup=before)
            proc.communicate("x", timeout=10)
            if proc.returncode:
                raise RuntimeError(command)
        finally:
            if proc.poll() is None:
                proc.kill()
            log.seek(0)
            diagnostics = log.read().splitlines()
        result["diagnostics"] = diagnostics
        return result


class SplitTests(unittest.TestCase):
    variant = "split"
    matched = False

    @classmethod
    def setUpClass(cls):
        cls.output = BASE / datetime.datetime.now().strftime(
            f"{cls.variant}-tests-%Y%m%d-%H%M%S-%f"
        )
        cls.output.mkdir()
        print(cls.output, flush=True)
        verify_dependencies(
            cls.output,
            split=cls.variant == "split",
            discovery=cls.variant == "enginefree",
        )

    def compare(
        self,
        name,
        decision=None,
        *,
        kind="late",
        env=None,
        args=(),
        qt=None,
        app=None,
        embedded=None,
        late_config=None,
        discovery="enginefree",
    ):
        qt = qt or PREFIX / "qt6"
        records = []
        for variant in ("production", self.variant):
            cmd, settings, _ = prepare(
                self.output,
                "platform-split",
                "controls",
                variant + "Auto",
                kind,
                False,
                False,
            )
            if app:
                cmd[0] = app / cmd[0].name
            roots = [qt / "plugins"]
            if self.matched:
                roots = [qt / ("prodA" if variant == "production" else "trial")]
            elif variant != "production":
                roots.insert(0, qt / variant)
            if variant == "enginefree":
                settings["PERF_DISCOVERY_PLUGIN"] = str(
                    roots[0] / "platformthemes/libqholonight.so"
                )
            settings.update(
                QT_PLUGIN_PATH=os.pathsep.join(map(str, roots)),
                QML_IMPORT_PATH=str(qt / "qml"),
                PERF_SPLIT_INSPECT="1",
                QT_FORCE_STDERR_LOGGING="1",
            )
            for key, value in (env or {}).items():
                if value is None:
                    settings.pop(key, None)
                else:
                    settings[key] = value
            row = inspect([*cmd, *args], settings)
            (self.output / f"{name}-{variant}.json").write_text(
                json.dumps(row, indent=2)
            )
            records.append(row)
            messages = row["diagnostics"]
            if variant == "split":
                self.assertIn("split=" + decision, messages)
                messages.remove("split=" + decision)
                if decision != "delegate":
                    roots.pop()
            if variant == "enginefree":
                if not self.matched:
                    roots.pop()
                self.assertEqual(row["decision"], discovery)
                if row["decision"] != "explicit":
                    reference = [
                        m for m in messages if m in ("reference=0", "reference=1")
                    ]
                    self.assertEqual(len(reference), 1)
                    messages.remove(reference[0])
            expected = sorted(
                str(root / "platformthemes/libqholonight.so") for root in roots
            )
            for state in (
                [row["mapped"], row["startup"]] if kind == "late" else [row["mapped"]]
            ):
                self.assertEqual(state["themes"], expected)
                check_quick(
                    name,
                    [Path(p).name for p in state["qt"]],
                    state is row["mapped"]
                    or variant != "split"
                    or decision == "delegate",
                )
            validate_origins(row, row["style"])
            modules = row["mapped"]["modules"]
            if row["style"] == "Holonight":
                self.assertIn(str(qt / "qml/Holonight/libholonight_qml.so"), modules)
            self.assertTrue(all(p.startswith(str(qt / "qml") + "/") for p in modules))
            config = (
                CONFIG if variant == "split" and decision == "resource" else embedded
            )
            self.assertEqual(
                (row["before"], row["after"]),
                (config, config if late_config is None else late_config),
            )
        for field in (
            "style",
            "Button",
            "TextField",
            "imports",
            "diagnostics",
        ):
            self.assertEqual(records[0][field], records[1][field], field)

        for field in ("qt", "modules"):
            self.assertEqual(
                records[0]["mapped"][field], records[1]["mapped"][field], field
            )

    def test_restore_style_before_late_load(self):
        # Explicit selection survives restoration of the launch environment.
        # The experimental split skips QQuickStyle initialization and loses it.
        for variant in ("production", self.variant):
            cmd, env, _ = prepare(self.output, "platform-split", "controls",
                                  variant + "Explicit", "late", False, False)
            if self.matched:
                env["QT_PLUGIN_PATH"] = str(PREFIX / "qt6" / ("prodA" if variant == "production" else "trial"))
            env.update(PERF_RESTORE_STYLE="1", PERF_SPLIT_INSPECT="1")
            row = inspect(cmd, env)
            validate_origins(row, "Fusion" if variant == "split" else "Holonight")

    def test_selection(self):
        self.compare("immediate", "delegate", kind="quick")
        self.compare("hybrid", "delegate", kind="hybrid")
        self.compare("late", "resource")
        self.compare("imperative", "resource", env={"PERF_SPLIT_IMPERATIVE": "1"})
        for style in ("Default", "Fusion", "Holonight"):
            with self.subTest(style=style):
                decision = "delegate" if style == "Default" else "explicit"
                self.compare(
                    "environment-" + style,
                    decision,
                    env={"QT_QUICK_CONTROLS_STYLE": style},
                    discovery="explicit" if style != "Default" else "enginefree",
                )
                self.compare(
                    "argument-" + style,
                    decision,
                    args=["-style", style],
                    discovery="explicit",
                )

    def test_configurations(self):
        for label, contents in (
            ("empty", ""),
            ("unrelated", "[Fusion]\nTheme=Dark\n"),
            ("default", "[Controls]\nStyle=Default\n"),
            ("fusion", FUSION),
            ("holonight", CONFIG),
        ):
            with self.subTest(label=label):
                discovery = "explicit" if contents in (CONFIG, FUSION) else "enginefree"
                conf = self.output / (label + ".conf")
                conf.write_text(contents)
                self.compare(
                    "external-" + label,
                    "delegate",
                    env={"QT_QUICK_CONTROLS_CONF": str(conf)},
                    discovery=discovery,
                )
                rcc = resource(self.output, "qtquickcontrols2.conf", contents)
                self.compare(
                    "embedded-" + label,
                    "delegate",
                    env={"PERF_SPLIT_RESOURCE": rcc},
                    embedded=contents,
                    discovery=discovery,
                )

    def test_precedence(self):
        shadow = self.output / "shadow"
        (shadow / "Holonight").mkdir(parents=True)
        (shadow / "Holonight/qmldir").write_text("module Holonight\n")
        for binary in ("split_late", "libsplit_scene.so"):
            os.link(BUILD / "benchmarks" / binary, shadow / binary)
        self.compare("app", "delegate", app=shadow)
        for i, root in enumerate(("qt/qml", "qt-project.org/imports")):
            rcc = resource(
                self.output, root + "/Holonight/qmldir", "module Holonight\n"
            )
            self.compare(
                "resource" + str(i), "delegate", env={"PERF_SPLIT_RESOURCE": rcc}
            )
        qml = str(PREFIX / "qt6/qml")
        self.compare("earlier", "delegate", env={"QML_IMPORT_PATH": f"{shadow}:{qml}"})
        self.compare("later", "delegate", env={"QML_IMPORT_PATH": f"{qml}:{shadow}"})
        self.compare("legacy", "delegate", env={"QML2_IMPORT_PATH": str(shadow)})
        self.compare(
            "legacy-only",
            "delegate",
            env={"QML_IMPORT_PATH": "", "QML2_IMPORT_PATH": qml},
        )
        self.compare(
            "legacy-shadow",
            "delegate",
            env={"QML_IMPORT_PATH": "", "QML2_IMPORT_PATH": f"{shadow}:{qml}"},
        )

    def test_layout(self):
        for omit in (
            "",
            "qml",
            "libholonight_qml.so",
            "libholonight_core_qml.so",
            "libholonight_controls_qml.so",
            "libholonight_impl_qml.so",
            "qmldir",
        ):
            with (
                self.subTest(omit=omit),
                tempfile.TemporaryDirectory(dir=self.output) as directory,
            ):
                qt = Path(directory) / "qt6"
                shutil.copytree(
                    PREFIX / "qt6",
                    qt,
                    copy_function=os.link,
                    ignore=shutil.ignore_patterns(omit),
                )
                self.compare(
                    "layout-" + (omit or "relocated"),
                    "delegate" if omit else "resource",
                    qt=qt,
                )


if __name__ == "__main__":
    unittest.main()
