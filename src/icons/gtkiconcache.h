// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

namespace Holonight {

using IconDirectories = QHash<QString, QSet<QString>>;

class GtkIconCache {
 public:
  [[nodiscard]] static std::optional<GtkIconCache> open(QByteArray bytes);
  // An empty set is a miss. A missing result indicates malformed cache data.
  [[nodiscard]] std::optional<QSet<QString>> directoriesFor(const QString& name) const;

 private:
  GtkIconCache(QByteArray bytes, QStringList directories, qsizetype bucket_offset, qsizetype bucket_count);

  QByteArray bytes_;
  QStringList directories_;
  qsizetype bucket_offset_;
  qsizetype bucket_count_;
};

}  // namespace Holonight
