// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonighttheme.h"
#include "holonightthemeplugin.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QQmlEngine>
#include <QQmlFile>
#include <QQuickStyle>
#include <QtQuickControls2/private/qquickstyle_p.h>

#include <dlfcn.h>
#include <optional>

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

// Mirror the production predicate so both path providers use identical checks.
bool matches(const QStringList& paths, const QDir& installation) {
  return resolvesToInstallation(paths, installation, QStringLiteral("Holonight"),
                                QStringLiteral("libholonight_qml.so")) &&
         resolvesToInstallation(paths, installation, QStringLiteral("Holonight/Core"),
                                QStringLiteral("libholonight_core_qml.so")) &&
         resolvesToInstallation(paths, installation, QStringLiteral("Holonight/Controls"),
                                QStringLiteral("libholonight_controls_qml.so")) &&
         resolvesToInstallation(paths, installation, QStringLiteral("Holonight/impl"),
                                QStringLiteral("libholonight_impl_qml.so"));
}

std::optional<QStringList> importRoots() {
  const bool plugin = QCoreApplication::testAttribute(Qt::AA_PluginApplication);
  QStringList roots;
  if (!plugin) roots.append(QCoreApplication::applicationDirPath());
  roots << "qrc:/qt-project.org/imports" << "qrc:/qt/qml";
  QStringList paths;
  if (!plugin) {
    for (const auto* key : {"QML2_IMPORT_PATH", "QML_IMPORT_PATH"}) {
      const auto value = qEnvironmentVariable(key);
      if (!value.isEmpty()) paths.append(value.split(QDir::listSeparator()));
    }
  }
  paths.append(QLibraryInfo::paths(QLibraryInfo::QmlImportsPath));
  for (const auto& path : paths) {
    // Let Qt interpret URLs, relative or empty components and duplicate promotion.
    if (!path.startsWith('/') || path.contains(':') || path.contains(QChar::ReplacementCharacter)) return std::nullopt;
    const auto canonical = QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty()) continue;
    if (roots.contains(canonical)) return std::nullopt;
    roots.append(canonical);
  }
  return roots;
}

const char* decision = "explicit";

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
  const auto roots = importRoots();
  const bool selected = matches(roots ? *roots : QQmlEngine().importPathList(), installation);
  decision = roots ? "enginefree" : "fallback";
  if (qEnvironmentVariableIsSet("PERF_SPLIT_INSPECT")) {
    const bool reference = matches(QQmlEngine().importPathList(), installation);
    if (selected != reference) qFatal("Discovery disagrees with QQmlEngine");
    qInfo("reference=%d", int(reference));
  }
  if (selected) {
    QQuickStyle::setStyle(QStringLiteral("Holonight"));
  }
}

}  // namespace

// Read by the benchmark only after the final timestamp.
extern "C" Q_DECL_EXPORT const char* discoveryDecision() { return decision; }

QPlatformTheme* HoloniightThemePlugin::create(const QString& key, const QStringList& /*params*/) {
  if (key.toLower() == QLatin1String("holonight")) {
    selectQuickControlsStyle();
    return new HoloniightTheme;
  }
  return nullptr;
}
