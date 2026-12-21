# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

"""Fresh-process installed style acceptance with no host/build QML search roots."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

probe, staged_qml, qt_qml, staged_plugins, config_lib, patchelf, qt_lib, gtk_cache_lib, staged_prefix = map(Path, sys.argv[1:])


def require(condition, message):
    if not condition:
        raise AssertionError(message)


with tempfile.TemporaryDirectory(prefix="uqc-isolated-") as temporary:
    root = Path(temporary)
    qt = root / "qt"
    qt.mkdir()
    for module in ("QtQml", "QtQuick"):
        shutil.copytree(qt_qml / module, qt / module)
    cases = {
        "complete": None,
        "module": 'module "Holonight" is not installed',
        "plugin": 'plugin "holonight_qml" not found',
        "core": 'module "Holonight.Core" is not installed',
        "impl": 'module "Holonight.impl" is not installed',
        "native": f"lib{root.name}_missing_config.so",
        "casing": 'module "HoloNight" is not installed',
        "explicit": None,
        "imperative": None,
        "platform": None,
        "platform-env": None,
        "platform-config": None,
        "platform-command": None,
        "platform-imperative": None,
        "platform-missing": None,
        "platform-incomplete": None,
        "platform-shadowed": None,
        "platform-unavailable": None,
    }
    for case, diagnostic in cases.items():
        fixture = root / case
        qml = fixture / staged_qml.relative_to(staged_prefix)
        qml.mkdir(parents=True)
        cache_lib = fixture / gtk_cache_lib.relative_to(staged_prefix)
        cache_lib.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(gtk_cache_lib, cache_lib)
        runtime = gtk_cache_lib.with_name("libholonight_appearance_runtime.so")
        shutil.copy2(runtime, cache_lib.parent)

        def omit(directory, names):
            excluded = set()
            if case in ("plugin", "platform-incomplete") and Path(directory) == staged_qml / "Holonight":
                excluded.add("libholonight_qml.so")
            if Path(directory) == staged_qml / "Holonight":
                excluded.add({"core": "Core", "impl": "impl"}.get(case, ""))
            return excluded.intersection(names)

        if case not in ("module", "platform-missing"):
            shutil.copytree(staged_qml / "Holonight", qml / "Holonight", ignore=omit)
        if case == "native":
            plugin = qml / "Holonight/libholonight_qml.so"
            dependencies = subprocess.check_output([patchelf, "--print-needed", plugin], text=True).splitlines()
            dependencies = [name for name in dependencies if "holonight_config" in name]
            require(len(dependencies) == 1, f"Configuration dependency not identified: {dependencies}")
            subprocess.run([patchelf, "--replace-needed", dependencies[0], diagnostic, plugin], check=True)
        source = fixture / "probe.qml"
        imports = "import QtQuick\nimport QtQuick.Controls as C\n"
        children = 'C.Button { objectName: "button" } C.TextField { objectName: "field" }'
        if case == "casing":
            imports += "import HoloNight\n"
        if case == "explicit":
            imports += "import QtQuick.Controls.Basic as B\nimport QtQuick.Controls.Fusion as F\n"
            children += ' B.Button { objectName: "basic" } F.TextField { objectName: "fusion" }'
        source.write_text(imports + "Item { " + children + " }\n")
        env = {key: value for key, value in os.environ.items()
               if not key.startswith(("QT_", "QML", "UQC_", "XDG_", "LD_", "HOLONIGHT_"))}
        runtime = fixture / "runtime"
        runtime.mkdir(mode=0o700)
        env.update(QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                   QT_QPA_PLATFORMTHEME="", QT_STYLE_OVERRIDE="", QT_QUICK_CONTROLS_STYLE="Holonight",
                   UQC_MODE=case, UQC_FIXTURE=str(qml), UQC_QT_MODULES=str(qt), UQC_SOURCE=str(source),
                   XDG_RUNTIME_DIR=str(runtime), XDG_CONFIG_HOME=str(fixture / "config"),
                   XDG_CACHE_HOME=str(fixture / "cache"), XDG_DATA_HOME=str(fixture / "data"),
                   HOLONIGHT_APPEARANCE_FILE=str(fixture / "missing.toml"), LD_LIBRARY_PATH=os.pathsep.join((str(cache_lib.parent), str(config_lib), str(qt_lib))))
        platform = case.startswith("platform")
        command = [str(probe)]
        if case == "imperative":
            command += ["-style", "Holonight"]
        if platform:
            plugins = fixture / staged_plugins.relative_to(staged_prefix)
            if case != "platform-unavailable":
                shutil.copytree(staged_plugins / "platformthemes", plugins / "platformthemes")
            conf = fixture / "controls.conf"
            conf.write_text("[Controls]\n" + ("Style=Fusion\n" if case == "platform-config" else ""))
            env.update(QT_QPA_PLATFORMTHEME="holonight", QT_PLUGIN_PATH=str(plugins),
                       QT_QUICK_CONTROLS_CONF=str(conf), QML_IMPORT_PATH=str(qml))
            env.pop("QT_QUICK_CONTROLS_STYLE")
            if case == "platform-env":
                env["QT_QUICK_CONTROLS_STYLE"] = "Fusion"
            if case == "platform-command":
                command += ["-style", "Fusion"]
                env["QT_QUICK_CONTROLS_STYLE"] = "Basic"
            if case == "platform-shadowed":
                shadow = fixture / "shadow"
                (shadow / "Holonight").mkdir(parents=True)
                (shadow / "Holonight/qmldir").write_text("module Holonight\n")
                env["QML_IMPORT_PATH"] = os.pathsep.join((str(shadow), str(qml)))
                env["UQC_SHADOW_PATH"] = str(shadow)
            if case == "platform-unavailable":
                # Request a platform theme that is unavailable even on a configured host.
                env["QT_QPA_PLATFORMTHEME"] = "holonight-absent"
        result = subprocess.run(command, env=env, text=True, capture_output=True, timeout=20)
        print(f"{case}: exit={result.returncode}\n{result.stdout}{result.stderr}", flush=True)
        require(result.returncode == (1 if diagnostic else 0), f"{case}: unexpected exit")
        report = json.loads(result.stdout)
        expected_imports = [str(qml), str(qt)]
        if case == "platform-shadowed":
            expected_imports.insert(0, env["UQC_SHADOW_PATH"])
        require(report["imports"] == expected_imports, f"{case}: import leak")
        for library in report["libraries"]:
            if "holonight" in Path(library).name.lower() and "config" not in Path(library).name.lower():
                require(library.startswith(str(fixture) + "/"), f"{case}: host/build library loaded: {library}")
        if diagnostic:
            require(diagnostic in report["errors"], f"{case}: missing intended diagnostic")
            continue
        require(not report["errors"] and not result.stderr.strip(), f"{case}: unexpected diagnostics")
        style = "QtQuick/Controls/Fusion" if case == "imperative" or (platform and case != "platform") else "Holonight"
        for name, control in (("button", "Button"), ("field", "TextField")):
            require(any(f"/{style}/{control}.qml" in url for url in report["origins"][name]),
                    f"{case}: wrong {name} origin")
        if style == "Holonight":
            for module in ("libholonight_qml.so", "Core/libholonight_core_qml.so", "impl/libholonight_impl_qml.so"):
                require(str(qml / "Holonight" / module) in report["libraries"], f"{case}: missing fixture plugin {module}")
        else:
            require(not any("libholonight_qml.so" in lib for lib in report["libraries"]), f"{case}: style plugin loaded")
        if case == "explicit":
            for name, path in (("basic", "Basic/Button"), ("fusion", "Fusion/TextField")):
                require(any(f"/QtQuick/Controls/{path}.qml" in url for url in report["origins"][name]),
                        f"{case}: competing import overridden")
        if platform:
            loaded = any(lib.startswith(str(plugins)) and "qholonight" in lib for lib in report["libraries"])
            require(loaded == (case != "platform-unavailable"), f"{case}: unexpected platform theme presence")
