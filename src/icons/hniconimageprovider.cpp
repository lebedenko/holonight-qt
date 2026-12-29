// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "hniconimageprovider.h"

#include "iconrenderer.h"
#include "iconthemeresolver_p.h"

#include <QFileInfo>
#include <QMutexLocker>
#include <QPainter>
#include <QSvgRenderer>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>

#include <future>
#include <mutex>

namespace Holonight {
namespace {

constexpr int kDefaultIconExtent = 24;
constexpr int kMaximumIconExtent = 1024;

[[nodiscard]] QColor queryColor(const QUrlQuery& query, const QString& key, const QColor& fallback) {
  const QColor color{query.queryItemValue(key)};
  return color.isValid() ? color : fallback;
}

[[nodiscard]] QSize logicalSize(const QUrlQuery& query, const QSize& requested_size) {
  if (requested_size.isValid() && !requested_size.isEmpty()) {
    if (requested_size.width() <= kMaximumIconExtent && requested_size.height() <= kMaximumIconExtent) {
      return requested_size;
    }
    return {};
  }
  bool parsed = false;
  const int size = query.queryItemValue(QStringLiteral("size")).toInt(&parsed);
  if (parsed && size > 0 && size <= kMaximumIconExtent) {
    return QSize{size, size};
  }
  return QSize{kDefaultIconExtent, kDefaultIconExtent};
}

}  // namespace

HnIconImageProvider::HnIconImageProvider() : QQuickImageProvider{QQuickImageProvider::Image} {}

QImage HnIconImageProvider::requestImage(const QString& identifier, QSize* size, const QSize& requested_size) {
  const qsizetype query_start = identifier.indexOf(QLatin1Char('?'));
  const QString encoded_source = query_start >= 0 ? identifier.left(query_start) : identifier;
  const QString encoded_query = query_start >= 0 ? identifier.mid(query_start + 1) : QString{};
  const QUrlQuery query{encoded_query};
  const QString source = QUrl::fromPercentEncoding(encoded_source.toUtf8());
  const QSize logical_size = logicalSize(query, requested_size);
  if (!logical_size.isValid() || logical_size.isEmpty()) {
    if (size != nullptr) {
      *size = {};
    }
    return {};
  }
  QString matched;
  QImage image;
  const auto request = query.queryItemValue(QStringLiteral("request"));
  if (!request.isEmpty() && !QThread::isMainThread()) {
    // Share the whole operation across engines, including misses. The URL
    // contains the generation, ordered candidates, roots, DPR and palette.
    auto inputs = query;
    inputs.removeAllQueryItems(QStringLiteral("request"));
    const QStringList key{encoded_source, inputs.toString(QUrl::FullyEncoded), QString::number(logical_size.width()),
                          QString::number(logical_size.height()), QString::number(artworkRevision())};
    using Result = std::pair<QImage, QString>;
    static std::mutex mutex;
    static QHash<QStringList, std::shared_future<Result>> pending;
    std::promise<Result> producer;
    std::shared_future<Result> existing;
    {
      const std::scoped_lock lock{mutex};
      existing = pending.value(key);
      if (!existing.valid()) {
        pending.insert(key, producer.get_future().share());
      }
    }
    if (existing.valid()) {
      std::tie(image, matched) = existing.get();
    } else {
      image = render(query, source, logical_size, matched);
      producer.set_value({image, matched});
      const std::scoped_lock lock{mutex};
      pending.remove(key);
    }
  } else {
    image = render(query, source, logical_size, matched);
  }
  if (size != nullptr) {
    *size = image.isNull() ? QSize{} : image.size();
  }
  if (!request.isEmpty() && !image.isNull()) {
    Q_EMIT resolved(request, matched);
  }
  return image;
}

QImage HnIconImageProvider::render(const QUrlQuery& query, const QString& source, const QSize& logical_size,
                                   QString& matched) {
  const IconSemanticColors colors{
      .text = queryColor(query, QStringLiteral("color"), QColor{QStringLiteral("#ffffffff")}),
      .highlight = queryColor(query, QStringLiteral("highlight"), QColor{QStringLiteral("#ffffffff")}),
      .positive = queryColor(query, QStringLiteral("positive"), QColor{QStringLiteral("#ffffffff")}),
      .neutral = queryColor(query, QStringLiteral("neutral"), QColor{QStringLiteral("#ffffffff")}),
      .negative = queryColor(query, QStringLiteral("negative"), QColor{QStringLiteral("#ffffffff")}),
      .accent = queryColor(query, QStringLiteral("accent"), {}),
      .background = queryColor(query, QStringLiteral("background"), {}),
      .highlightedText = queryColor(query, QStringLiteral("highlightedText"), {}),
  };

  qreal dpr = query.queryItemValue(QStringLiteral("dpr")).toDouble();
  if (!qIsFinite(dpr) || dpr < 1 || dpr > 8) {
    dpr = 1;
  }
  const int extent = query.queryItemValue(QStringLiteral("size")).toInt();
  const QSize asset_size = query.hasQueryItem(QStringLiteral("dpr")) && extent > 0 && extent <= kMaximumIconExtent
                               ? QSize{extent, extent}
                               : logical_size;
  const auto asset = resolveAsset(query, source, asset_size, extent, dpr);
  if (!asset.isValid()) {
    return {};
  }
  matched = asset.name;
  const bool semantic = query.queryItemValue(QStringLiteral("semantic")) != QStringLiteral("0");
  const bool symbolic = asset.name.endsWith(QStringLiteral("-symbolic")) ||
                        (semantic && (source.contains(QLatin1Char('/')) || source.contains(QLatin1Char(':'))));
  const QString cache_key =
      QString::number(QThread::isMainThread()) + QLatin1Char('|') + query.queryItemValue(QStringLiteral("revision")) +
      QLatin1Char('|') + QString::number(static_cast<int>(colors.accent.isValid())) +
      QString::number(static_cast<int>(colors.background.isValid())) +
      QString::number(static_cast<int>(colors.highlightedText.isValid())) + QLatin1Char('|') +
      colors.accent.name(QColor::HexArgb) + QLatin1Char('|') + colors.background.name(QColor::HexArgb) +
      QLatin1Char('|') + colors.highlightedText.name(QColor::HexArgb) + QLatin1Char('|') +
      query.queryItemValue(QStringLiteral("state")) + QLatin1Char('|') + QString::number(dpr) + QLatin1Char('|') +
      QFileInfo(asset.path).suffix().toLower() + QLatin1Char('|') + QString::fromLatin1(asset.revision) +
      QLatin1Char('|') + QString::number(logical_size.width()) + QLatin1Char('x') +
      QString::number(logical_size.height()) + QLatin1Char('|') + colors.text.name(QColor::HexArgb) + QLatin1Char('|') +
      colors.highlight.name(QColor::HexArgb) + QLatin1Char('|') + colors.positive.name(QColor::HexArgb) +
      QLatin1Char('|') + colors.neutral.name(QColor::HexArgb) + QLatin1Char('|') +
      colors.negative.name(QColor::HexArgb) + QLatin1Char('|') + query.queryItemValue(QStringLiteral("palette")) +
      QLatin1Char('|') + (semantic ? QLatin1Char('1') : QLatin1Char('0')) + QLatin1Char('|') +
      (symbolic ? QLatin1Char('1') : QLatin1Char('0'));

  if (const QImage cached = beginRequest(cache_key); !cached.isNull()) {
    return cached;
  }

  const QImage image = IconRenderer::renderImage(asset.path, asset.bytes, logical_size, colors, semantic, symbolic);
  finishRequest(cache_key, image);
  return image;
}

ResolvedIcon HnIconImageProvider::resolveAsset(const QUrlQuery& query, const QString& source, QSize asset_size,
                                               int extent, qreal dpr) {
  if (query.hasQueryItem(QStringLiteral("deferred"))) {
    const auto paths = [&](const QString& key) {
      auto roots = query.allQueryItemValues(key, QUrl::FullyEncoded);
      for (auto& root : roots) {
        root = QUrl::fromPercentEncoding(root.toLatin1());
      }
      return roots;
    };
    const IconThemeContext context{
        .themes = query.allQueryItemValues(QStringLiteral("theme")),
        .roots = paths(QStringLiteral("root")),
        .fallback_paths = paths(QStringLiteral("fallbackRoot")),
    };
    const auto names = paths(QStringLiteral("candidate"));
    if (!names.isEmpty()) {
      return context.resolve(names, asset_size, dpr);
    }
    return source.contains(QLatin1Char('/')) ? sourceAsset(source) : context.resolve(source, asset_size, dpr);
  }
  // Legacy URLs allow the Image caller to override the requested logical size.
  if (query.hasQueryItem(QStringLiteral("resolvedAsset")) && asset_size == QSize{extent, extent}) {
    auto asset = assetAt(QUrl::fromPercentEncoding(
        query.queryItemValue(QStringLiteral("resolvedAsset"), QUrl::FullyEncoded).toLatin1()));
    asset.name = query.queryItemValue(QStringLiteral("matched"));
    return asset;
  }
  return source.contains(QLatin1Char('/')) ? sourceAsset(source) : IconThemeResolver::resolve(source, asset_size, dpr);
}

QImage HnIconImageProvider::beginRequest(const QString& cache_key) {
  QMutexLocker locker = QMutexLocker{&mutex_};
  while (true) {
    const auto cached = cache_.constFind(cache_key);
    if (cached != cache_.constEnd()) {
      return *cached;
    }
    if (!in_flight_.contains(cache_key)) {
      in_flight_.insert(cache_key);
      break;
    }
    cache_ready_.wait(&mutex_);
  }
  return {};
}

void HnIconImageProvider::finishRequest(const QString& cache_key, const QImage& image) {
  const QMutexLocker locker{&mutex_};
  in_flight_.remove(cache_key);
  if (!image.isNull()) {
    const qsizetype byte_count = image.sizeInBytes();
    while (!cache_.isEmpty() && cache_cost_bytes_ + byte_count > kMaximumCacheCostBytes) {
      auto oldest = cache_.begin();
      cache_cost_bytes_ -= oldest->sizeInBytes();
      cache_.erase(oldest);
    }
    if (byte_count <= kMaximumCacheCostBytes) {
      cache_.insert(cache_key, image);
      cache_cost_bytes_ += byte_count;
    }
  }
  cache_ready_.wakeAll();
}

int HnIconImageProvider::cacheSize() const {
  const QMutexLocker locker{&mutex_};
  return static_cast<int>(cache_.size());
}

}  // namespace Holonight
