// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonighttheme.h"
#include "holonightthemeplugin.h"

#ifdef PROFILE_IMPORT_PATHS
#include <QQmlEngine>
#endif

QPlatformTheme* HoloniightThemePlugin::create(const QString& key, const QStringList& /*params*/) {
  if (key.toLower() != QLatin1String("holonight")) {
    return nullptr;
  }
#ifdef PROFILE_IMPORT_PATHS
  const auto paths = QQmlEngine().importPathList();
#endif
  return new HoloniightTheme;
}
