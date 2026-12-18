// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonightthemeplugin.h"

#include "holonighttheme.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QQmlEngine>
#include <QQmlFile>
#include <QQuickStyle>
#include <QtQuickControls2/private/qquickstyle_p.h>

#include <dlfcn.h>

namespace {

bool resolvesToInstallation(const QStringList& paths, const QDir& installation, const QString& module,
                            const QString& plugin) {
  const auto relativeQmldir = module + QStringLiteral("/qmldir");
  const auto expected = QFileInfo(installation.filePath(relativeQmldir)).canonicalFilePath();
  if (expected.isEmpty() || !QFileInfo(installation.filePath(module + QLatin1Char('/') + plugin)).isReadable()) {
    return false;
  }

  for (const auto& path : paths) {
    const auto root = QQmlFile::isLocalFile(path) ? QQmlFile::urlToLocalFileOrQrc(path) : path;
    if (const QFileInfo candidate(QDir(root).filePath(relativeQmldir)); candidate.exists()) {
      return candidate.canonicalFilePath() == expected;
    }
  }
  return false;
}

void selectQuickControlsStyle() {
  // QPA can be initialized before QGuiApplication processes its -style argument.
  const auto arguments = QCoreApplication::arguments();
  for (const auto& argument : arguments.sliced(1)) {
    if (argument == QStringLiteral("-style") || argument == QStringLiteral("--style") ||
        argument.startsWith(QStringLiteral("-style=")) || argument.startsWith(QStringLiteral("--style="))) {
      return;
    }
  }
  QQuickStyle::name();
  if (!QQuickStylePrivate::isUsingDefaultStyle()) {
    return;
  }

  // A local static object resides in this plugin and can identify its loaded DSO.
  static const char plugin_anchor = 0;
  Dl_info plugin{};
  if (dladdr(&plugin_anchor, &plugin) == 0) {
    return;
  }
  const QDir installation(QFileInfo(QString::fromLocal8Bit(plugin.dli_fname))
                              .absoluteDir()
                              .filePath(QStringLiteral(HOLONIGHT_PLATFORMTHEME_QML_PATH)));
  const auto paths = QQmlEngine().importPathList();
  if (resolvesToInstallation(paths, installation, QStringLiteral("Holonight"), QStringLiteral("libholonight_qml.so")) &&
      resolvesToInstallation(paths, installation, QStringLiteral("Holonight/Core"),
                             QStringLiteral("libholonight_core_qml.so")) &&
      resolvesToInstallation(paths, installation, QStringLiteral("Holonight/Controls"),
                             QStringLiteral("libholonight_controls_qml.so")) &&
      resolvesToInstallation(paths, installation, QStringLiteral("Holonight/impl"),
                             QStringLiteral("libholonight_impl_qml.so"))) {
    QQuickStyle::setStyle(QStringLiteral("Holonight"));
  }
}

}  // namespace

QPlatformTheme* HoloniightThemePlugin::create(const QString& key, const QStringList& /*params*/) {
  if (key.toLower() == QLatin1String("holonight")) {
    selectQuickControlsStyle();
    return new HoloniightTheme;
  }
  return nullptr;
}
