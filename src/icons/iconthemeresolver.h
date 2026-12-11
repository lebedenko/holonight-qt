// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>
#include <QStringList>

namespace Holonight {

struct IconAsset {
  QString path;
  QByteArray bytes;
  QByteArray revision;
};

struct IconThemeContext {
  QStringList themes;
  QStringList roots;
  QStringList fallback_paths;

  bool operator==(const IconThemeContext&) const = default;
};

class IconThemeResolver {
 public:
  [[nodiscard]] static QString resolveIconPath(const QString& source, QSize size = QSize{24, 24}, qreal scale = 1.0);
  [[nodiscard]] static IconThemeContext themeContext();
  [[nodiscard]] static IconAsset resolveAsset(const QString& source, QSize size, qreal scale);
  [[nodiscard]] static IconAsset resolveAsset(const QString& source, QSize size, qreal scale,
                                              const IconThemeContext& context);
  [[nodiscard]] static IconAsset resolveAssetForLogicalExtent(const QString& source, QSize pixels, int logical_extent);
  [[nodiscard]] static IconAsset assetAt(const QString& path);
  [[nodiscard]] static QByteArray readIconBytes(const QString& path);
};

}  // namespace Holonight
