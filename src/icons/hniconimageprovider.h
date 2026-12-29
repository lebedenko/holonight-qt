// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QSet>
#include <QWaitCondition>

QT_BEGIN_NAMESPACE
class QUrlQuery;
QT_END_NAMESPACE

namespace Holonight {

struct ResolvedIcon;

class HnIconImageProvider final : public QQuickImageProvider {
  Q_OBJECT
 public:
  HnIconImageProvider();

  [[nodiscard]] QImage requestImage(const QString& identifier, QSize* size, const QSize& requested_size) override;
  [[nodiscard]] int cacheSize() const;

 Q_SIGNALS:
  void resolved(const QString& request, const QString& name);

 private:
  QImage render(const QUrlQuery& query, const QString& source, const QSize& logical_size, QString& matched);
  static ResolvedIcon resolveAsset(const QUrlQuery& query, const QString& source, QSize asset_size, int extent,
                                   qreal dpr);
  QImage beginRequest(const QString& cache_key);
  void finishRequest(const QString& cache_key, const QImage& image);
  static constexpr qsizetype kMaximumCacheCostBytes = 16 * 1024 * 1024;

  mutable QMutex mutex_;
  QWaitCondition cache_ready_;
  QHash<QString, QImage> cache_;
  QSet<QString> in_flight_;
  qsizetype cache_cost_bytes_ = 0;
};

}  // namespace Holonight
