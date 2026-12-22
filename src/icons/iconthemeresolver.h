// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>
#include <QStringList>

namespace Holonight {

struct ResolvedIcon {
  QString name;
  QString path;
  QByteArray bytes;
  QByteArray revision;
  [[nodiscard]] bool isValid() const { return !path.isEmpty(); }
};

class IconThemeResolver {
 public:
  [[nodiscard]] static ResolvedIcon resolve(const QString& name, QSize size = {24, 24}, qreal dpr = 1.0);
  [[nodiscard]] static ResolvedIcon resolve(const QStringList& names, QSize size = {24, 24}, qreal dpr = 1.0);
};

}  // namespace Holonight
