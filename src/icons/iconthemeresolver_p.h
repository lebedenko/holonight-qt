// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "iconthemeresolver.h"

namespace Holonight {

struct IconThemeContext {
  QStringList themes;
  QStringList roots;
  QStringList fallback_paths;

  [[nodiscard]] static IconThemeContext current();
  [[nodiscard]] ResolvedIcon resolve(const QString& source, QSize size, qreal scale, int logical_extent = 0) const;
  [[nodiscard]] ResolvedIcon resolve(const QStringList& names, QSize size, qreal scale) const;
  bool operator==(const IconThemeContext&) const = default;
};

[[nodiscard]] quint64 artworkRevision();
void requestArtworkRefresh();
[[nodiscard]] ResolvedIcon assetAt(const QString& path);
[[nodiscard]] ResolvedIcon sourceAsset(const QString& source);

}  // namespace Holonight
