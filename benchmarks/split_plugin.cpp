// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonighttheme.h"
#include "holonightthemeplugin.h"

#include <QCoreApplication>
#include <QDir>
#include <QPluginLoader>
#include <QResource>
#include <QScopedValueRollback>

#include <dlfcn.h>
#include <link.h>
#include <string_view>

namespace {
bool quickLoaded() {
  return dl_iterate_phdr(
             [](dl_phdr_info* info, size_t, void*) -> int {
               std::string_view path(info->dlpi_name);
               const auto name = path.substr(path.rfind('/') + 1);
               return name.starts_with("libQt6Quick") || name.starts_with("libQt6Qml");
             },
             nullptr) != 0;
}

enum class Style { Implicit, Explicit, Delegate };

Style requestedStyle() {
  const auto style = qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE");

  const auto args = QCoreApplication::arguments();
  for (qsizetype i = 1; i < args.size(); ++i) {
    const auto& arg = args[i];
    if (arg == "-style" || arg == "--style" || arg.startsWith("-style=") || arg.startsWith("--style=")) {
      const auto value = arg.contains('=') ? arg.section('=', 1) : args.value(i + 1);
      return !value.isEmpty() && value.compare("Default", Qt::CaseInsensitive) != 0 ? Style::Explicit : Style::Delegate;
    }
  }
  if (style.isEmpty()) return Style::Implicit;
  return style.compare("Default", Qt::CaseInsensitive) == 0 ? Style::Delegate : Style::Explicit;
}

bool matchesInstallation(const QDir& root) {
  // Accept only a single, absolute first import root. Leave path merging,
  // URL conversion, platform defaults and duplicate removal to Qt.
  const auto path = qEnvironmentVariable("QML_IMPORT_PATH");
  if (path.contains(':') || path != root.absolutePath() || root.canonicalPath() != path ||
      !qEnvironmentVariableIsEmpty("QML2_IMPORT_PATH") || QCoreApplication::testAttribute(Qt::AA_PluginApplication))
    return false;
  const QStringList earlier{QCoreApplication::applicationDirPath(), ":/qt-project.org/imports", ":/qt/qml"};
  const auto module = [&](const QString& name, const QString& plugin) {
    const QString relative = "Holonight" + name + "/qmldir";
    for (const auto& prefix : earlier)
      if (QFileInfo::exists(prefix + "/" + relative)) return false;
    for (const auto& file : {relative, "Holonight" + name + "/libholonight" + plugin + "_qml.so"}) {
      const QFileInfo info(root, file);
      if (!info.isFile() || !info.isReadable() || info.canonicalFilePath() != info.absoluteFilePath()) return false;
    }
    return true;
  };
  return module("", "") && module("/Core", "_core") && module("/Controls", "_controls") && module("/impl", "_impl");
}

void decision(const char* reason) {
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT")) qInfo("split=%s", reason);
}
}  // namespace

QPlatformTheme* HoloniightThemePlugin::create(const QString& key, const QStringList& params) {
  if (key.compare("holonight", Qt::CaseInsensitive) != 0) return nullptr;
  static const char anchor = 0;
  Dl_info self{};
  if (!dladdr(&anchor, &self)) return nullptr;
  const auto dir = QFileInfo(QString::fromLocal8Bit(self.dli_fname)).canonicalPath();
  const QDir qt(QDir::cleanPath(dir + "/../.."));
  if (!quickLoaded()) {
    const auto style = requestedStyle();
    if (style == Style::Explicit) {
      decision("explicit");
      return new HoloniightTheme;
    }
    if (style == Style::Implicit && qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_CONF") &&
        !QFileInfo::exists(":/qtquickcontrols2.conf") && matchesInstallation(QDir(qt.filePath("qml"))) &&
        QResource::registerResource(dir + "/style.rcc")) {
      decision("resource");
      return new HoloniightTheme;
    }
  }

  const auto path = qt.filePath("plugins/platformthemes/libqholonight.so");
  if (QFileInfo(path).canonicalFilePath() != path || QFileInfo(path) == QFileInfo(self.dli_fname))
    qFatal("Unexpected delegate path");
  static QPluginLoader loader(path);
  loader.setLoadHints(QLibrary::PreventUnloadHint);
  auto* delegate = qobject_cast<QPlatformThemePlugin*>(loader.instance());
  if (!delegate || delegate == this || loader.fileName() != path) qFatal("Invalid production delegate");
  static thread_local bool delegating = false;
  if (delegating) qFatal("Recursive platform delegation");
  QScopedValueRollback guard(delegating, true);
  decision("delegate");
  return delegate->create(key, params);
}
