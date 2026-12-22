// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "hniconprovider.h"

#include "hniconimageprovider.h"
#include "iconrenderer.h"
#include "iconthemeresolver_p.h"

#include <QCoreApplication>
#include <QDebug>
#include <QEvent>
#include <QIcon>
#include <QQmlEngine>
#include <QTimer>
#include <QUrlQuery>

#include <algorithm>

namespace {

constexpr auto kProviderRegistrationProperty = "_holonightIconProviderRegistered";
constexpr int kMaximumIconExtent = 1024;

[[nodiscard]] QString colorString(const QColor& color) { return color.name(QColor::HexArgb); }

[[nodiscard]] QString paletteHash(const QColor& highlight, const QColor& positive, const QColor& neutral,
                                  const QColor& negative) {
  const QString colors = colorString(highlight) + colorString(positive) + colorString(neutral) + colorString(negative);
  return QString::number(qHash(colors), 16);
}

}  // namespace

HnIconProvider::HnIconProvider(QObject* parent) : QObject{parent} {
  // QIcon has no change signal for fallback names or search paths. Sample only
  // the context and existing inotify stream, never probe candidates here.
  using Holonight::IconThemeContext;
  auto* timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this,
          [this, context = IconThemeContext::current(), revision = Holonight::artworkRevision()] mutable {
            const auto next = IconThemeContext::current();
            const auto artwork = Holonight::artworkRevision();
            if (next != context || artwork != revision) {
              context = next;
              revision = artwork;
              ++theme_revision_;
              Q_EMIT themeRevisionChanged();
            }
          });
  timer->start(200);
  if (auto* app = QCoreApplication::instance()) {
    app->installEventFilter(this);
  }
}

bool HnIconProvider::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::ThemeChange && !theme_change_pending_) {
    theme_change_pending_ = true;
    // Let the platform theme finish handling the event before reading QIcon.
    QTimer::singleShot(0, this, [this] {
      theme_change_pending_ = false;
      ++theme_revision_;
      Q_EMIT themeRevisionChanged();
    });
  }
  return QObject::eventFilter(watched, event);
}

void HnIconProvider::ensureProviderRegistered() {
  QQmlEngine* engine = qmlEngine(this);
  if (engine == nullptr || engine->property(kProviderRegistrationProperty).toBool()) {
    return;
  }

  auto* provider = new Holonight::HnIconImageProvider{};
  connect(provider, &Holonight::HnIconImageProvider::resolved, this, &HnIconProvider::resolved, Qt::QueuedConnection);
  engine->addImageProvider(QStringLiteral("hnicons"), provider);
  engine->setProperty(kProviderRegistrationProperty, true);
}

QString HnIconProvider::sourceUrl(const QUrl& source, int size, const QColor& color, const QColor& highlight,
                                  const QColor& positive, const QColor& neutral, const QColor& negative,
                                  int palette_revision, bool semantic) {
  return buildSourceUrl(source, size, 1.0, color, highlight, positive, neutral, negative, palette_revision, semantic);
}

QString HnIconProvider::buildSourceUrl(const QUrl& source, int size, qreal dpr, const QColor& color,
                                       const QColor& highlight, const QColor& positive, const QColor& neutral,
                                       const QColor& negative, int palette_revision, bool semantic, bool asynchronous,
                                       const QStringList& names) {
  const QString source_string = names.empty() ? source.toString() : QStringLiteral("candidates");
  if (source_string.isEmpty() || source_string.startsWith(QStringLiteral("image://"))) {
    return {};
  }

  ensureProviderRegistered();
  const int extent = std::clamp(size, 1, kMaximumIconExtent);
  QUrlQuery query;
  if (asynchronous) {
    query.addQueryItem(QStringLiteral("request"), QString::number(++next_request_));
    for (const auto& name : names) {
      query.addQueryItem(QStringLiteral("candidate"), QString::fromLatin1(QUrl::toPercentEncoding(name)));
    }
    const auto context = Holonight::IconThemeContext::current();
    query.addQueryItem(QStringLiteral("deferred"), QString::number(themeRevision()));
    for (const auto& theme : context.themes) {
      query.addQueryItem(QStringLiteral("theme"), theme);
    }
    for (const auto& root : context.roots) {
      query.addQueryItem(QStringLiteral("root"), QString::fromLatin1(QUrl::toPercentEncoding(root)));
    }
    for (const auto& root : context.fallback_paths) {
      query.addQueryItem(QStringLiteral("fallbackRoot"), QString::fromLatin1(QUrl::toPercentEncoding(root)));
    }
  } else {
    Holonight::ResolvedIcon asset;
    if (!names.isEmpty()) {
      asset = Holonight::IconThemeResolver::resolve(names, QSize{extent, extent}, dpr);
    } else if (source_string.contains(QLatin1Char('/'))) {
      asset = Holonight::sourceAsset(source_string);
    } else {
      asset = Holonight::IconThemeResolver::resolve(source_string, QSize{extent, extent}, dpr);
    }
    if (qEnvironmentVariableIsSet("HOLONIGHT_RENDER_DIAGNOSTICS")) {
      qInfo() << "HN_ICON" << source_string << "theme" << QIcon::themeName() << "fallback" << QIcon::fallbackThemeName()
              << "paths" << QIcon::themeSearchPaths() << "qtFound" << QIcon::hasThemeIcon(source_string)
              << "providerPath" << asset.path;
    }
    query.addQueryItem(QStringLiteral("matched"), asset.name);
    query.addQueryItem(QStringLiteral("sourceRevision"), QString::fromLatin1(asset.revision));
    query.addQueryItem(QStringLiteral("resolvedAsset"), QString::fromLatin1(QUrl::toPercentEncoding(asset.path)));
  }
  query.addQueryItem(QStringLiteral("semantic"), semantic ? QStringLiteral("1") : QStringLiteral("0"));
  query.addQueryItem(QStringLiteral("size"), QString::number(extent));
  query.addQueryItem(QStringLiteral("color"), colorString(color));
  query.addQueryItem(QStringLiteral("highlight"), colorString(highlight));
  query.addQueryItem(QStringLiteral("positive"), colorString(positive));
  query.addQueryItem(QStringLiteral("neutral"), colorString(neutral));
  query.addQueryItem(QStringLiteral("negative"), colorString(negative));
  query.addQueryItem(QStringLiteral("palette"), paletteHash(highlight, positive, neutral, negative));
  query.addQueryItem(QStringLiteral("revision"), QString::number((std::max)(palette_revision, 0)));
  return QStringLiteral("image://hnicons/%1?%2")
      .arg(QString::fromLatin1(QUrl::toPercentEncoding(source_string)), query.toString(QUrl::FullyEncoded));
}

QString HnIconProvider::sourceUrlWithOptions(const QUrl& source, int size, const QVariantMap& options) {
  auto color = [&](const char* key) { return options.value(QLatin1String(key)).value<QColor>(); };
  Holonight::IconSemanticColors base{
      .text = color("color"),
      .highlight = color("highlight"),
      .positive = color("positive"),
      .neutral = color("neutral"),
      .negative = color("negative"),
      .accent = color("accent"),
      .background = color("background"),
      .highlightedText = color("highlightedText"),
  };
  auto disabled = base;
  auto disabledColor = [&](const char* key, const QColor& fallback) {
    const auto value = color(key);
    return value.isValid() ? value : fallback;
  };
  disabled.text = disabledColor("disabledColor", base.text);
  disabled.background = disabledColor("disabledBackground", base.background);
  disabled.highlight = disabledColor("disabledHighlight", base.highlight);
  disabled.highlightedText = disabledColor("disabledHighlightedText", base.highlightedText);
  disabled.accent = disabledColor("disabledAccent", Holonight::blendIconColor(base.accent, disabled.background, 0.5));
  disabled.positive =
      disabledColor("disabledPositive", Holonight::blendIconColor(base.positive, disabled.background, 0.5));
  disabled.neutral =
      disabledColor("disabledNeutral", Holonight::blendIconColor(base.neutral, disabled.background, 0.5));
  disabled.negative =
      disabledColor("disabledNegative", Holonight::blendIconColor(base.negative, disabled.background, 0.5));
  const int state = options.value(QStringLiteral("state"), 0).toInt();
  const auto resolved = Holonight::resolveIconColors(base, disabled, static_cast<Holonight::IconState>(state));
  qreal dpr = options.value(QStringLiteral("dpr"), 1.0).toDouble();
  if (!qIsFinite(dpr) || dpr < 1 || dpr > 8) {
    dpr = 1;
  }
  QString url = buildSourceUrl(
      source, size, dpr, resolved.text, resolved.highlight, resolved.positive, resolved.neutral, resolved.negative,
      options.value(QStringLiteral("revision"), 0).toInt(), options.value(QStringLiteral("semantic"), true).toBool(),
      options.value(QStringLiteral("asynchronous"), false).toBool(),
      options.value(QStringLiteral("names")).toStringList());
  if (url.isEmpty()) {
    return url;
  }
  QUrl parsed{url};
  QUrlQuery query{parsed};
  for (const auto& entry : {
           qMakePair(QStringLiteral("accent"), resolved.accent),
           qMakePair(QStringLiteral("background"), resolved.background),
           qMakePair(QStringLiteral("highlightedText"), resolved.highlightedText),
       }) {
    if (entry.second.isValid()) {
      query.addQueryItem(entry.first, colorString(entry.second));
    }
  }
  query.addQueryItem(QStringLiteral("state"), QString::number(state));
  query.addQueryItem(QStringLiteral("dpr"), QString::number(dpr));
  parsed.setQuery(query);
  return parsed.toString(QUrl::FullyEncoded);
}

QString HnIconProvider::resolve(const QString& name, int size, qreal dpr) {
  return Holonight::IconThemeResolver::resolve(name, {size, size}, dpr).name;
}
QString HnIconProvider::resolve(const QStringList& names, int size, qreal dpr) {
  return Holonight::IconThemeResolver::resolve(names, {size, size}, dpr).name;
}

QVariantMap HnIconProvider::request(const QUrl& source, int size, const QVariantMap& options) {
  const QUrl url(sourceUrlWithOptions(source, size, options));
  const QUrlQuery query(url);
  return {
      {QStringLiteral("url"), url},
      {QStringLiteral("id"), query.queryItemValue(QStringLiteral("request"))},
      {QStringLiteral("name"), query.queryItemValue(QStringLiteral("matched"), QUrl::FullyDecoded)},
  };
}
