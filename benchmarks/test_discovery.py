# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Run the split compatibility matrix against engine-free discovery as well."""

import os
import unittest

import test_split
from probe import PREFIX, local_app
from test_split import CONFIG, FUSION, resource

QML = PREFIX / "qt6/qml"


class DiscoveryTests(test_split.SplitTests):
    variant = "enginefree"

    def test_default_paths(self):
        shadow = self.output / "default-shadow"
        (shadow / "Holonight").mkdir(parents=True)
        (shadow / "Holonight/qmldir").write_text("module Holonight\n")
        for name, paths in [
            ("default", [QML]),
            ("default-earlier", [shadow, QML]),
            ("default-later", [QML, shadow]),
        ]:
            with self.subTest(name=name):
                self.compare(
                    name,
                    app=local_app(self.output / name, paths),
                    env={"QML_IMPORT_PATH": None},
                )

    def test_paths(self):
        link = self.output / "link"
        link.symlink_to(QML)
        for name, value, decision in [
            ("relative", os.path.relpath(QML), "fallback"),
            ("duplicate", f"{QML}:{QML}", "fallback"),
            ("link", str(link), "enginefree"),
            ("missing", f"{self.output}/absent:{QML}", "enginefree"),
            ("empty-element", f":{QML}", "fallback"),
            ("url", QML.as_uri(), "fallback"),
        ]:
            with self.subTest(name=name):
                self.compare(name, env={"QML_IMPORT_PATH": value}, discovery=decision)

    def test_shadows(self):
        for module in (
            "Holonight",
            "Holonight/Core",
            "Holonight/Controls",
            "Holonight/impl",
        ):
            label = module.replace("/", "-")
            shadow = self.output / label
            (shadow / module).mkdir(parents=True)
            contents = "module " + module.replace("/", ".") + "\n"
            (shadow / module / "qmldir").write_text(contents)
            for i, (legacy, modern) in enumerate(((shadow, QML), (QML, shadow))):
                self.compare(
                    f"{label}-env-{i}",
                    env={
                        "QML2_IMPORT_PATH": str(legacy),
                        "QML_IMPORT_PATH": str(modern),
                    },
                )
            for i, root in enumerate(("qt/qml", "qt-project.org/imports")):
                rcc = resource(self.output, f"{root}/{module}/qmldir", contents)
                self.compare(
                    f"{label}-resource-{i}",
                    env={"PERF_SPLIT_RESOURCE": rcc},
                )

    def test_plugin_application(self):
        for default in (False, True):
            app = local_app(self.output / f"plugin-{default}", [QML] if default else [])
            (app / "Holonight").mkdir()
            (app / "Holonight/qmldir").write_text("module Holonight\n")
            self.compare(
                f"plugin-{default}",
                app=app,
                env={"PERF_PLUGIN_APPLICATION": "1"},
            )

    def test_late_resource(self):
        for i, contents in enumerate((CONFIG, FUSION)):
            rcc = resource(self.output, "qtquickcontrols2.conf", contents)
            self.compare(
                f"late-resource-{i}",
                env={"PERF_LATE_RESOURCE": rcc},
                late_config=contents,
            )


if __name__ == "__main__":
    unittest.main()
