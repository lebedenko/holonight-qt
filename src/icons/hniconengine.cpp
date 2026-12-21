// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "hniconengine.h"

#include "appearance_runtime.h"
#include "iconrenderer.h"
#include "iconthemeresolver.h"
#include "themeresolver.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QSvgRenderer>

#include <algorithm>

namespace Holonight {
namespace {

[[nodiscard]] IconSemanticColors colorsForMode(QIcon::Mode mode) {
  const auto* reader = sharedAppearanceReader();
  const auto tokens =
      reader != nullptr ? ThemeResolver::resolve(reader->appearance()) : ThemeResolver::resolve(bootstrapAppearance());
  const QPalette palette = QGuiApplication::palette().resolve(buildPalette(tokens));
  auto colors = [&](QPalette::ColorGroup group) -> IconSemanticColors {
    const auto background = palette.color(group, QPalette::Window);
    const bool disabled = group == QPalette::Disabled;
    auto status = [&](const QColor& color) { return disabled ? blendIconColor(color, background, 0.5) : color; };
    return {
        .text = palette.color(group, QPalette::Text),
        .highlight = palette.color(group, QPalette::Highlight),
        .positive = status(tokens.success),
        .neutral = status(tokens.warning),
        .negative = status(tokens.error),
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        .accent = palette.color(group, QPalette::Accent),
#else
        .accent = status(tokens.primary),
#endif
        .background = background,
        .highlightedText = palette.color(group, QPalette::HighlightedText),
    };
  };
  // QIconEngine has no owning-widget palette; use the live application palette.
  IconState state = IconState::Normal;
  if (mode == QIcon::Selected) {
    state = IconState::Selected;
  } else if (mode == QIcon::Disabled) {
    state = IconState::Disabled;
  }
  return resolveIconColors(colors(QPalette::Active), colors(QPalette::Disabled), state);
}

}  // namespace

void HnIconEngine::refreshAppearance() {
  if (auto* reader = sharedAppearanceReader()) {
    reader->reload();
  }
}

HnIconEngine::HnIconEngine(QString name) : name_{std::move(name)} {}

HnIconEngine::HnIconEngine(QString name, int logical_extent)
    : name_{std::move(name)}, logical_extent_{logical_extent} {}

QIconEngine* HnIconEngine::clone() const { return new HnIconEngine{name_, logical_extent_}; }

void HnIconEngine::paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) {
  const QPixmap image = pixmap(rect.size(), mode, state);
  painter->drawPixmap(rect, image);
}

QPixmap HnIconEngine::pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) {
  return scaledPixmap(size, mode, state, 1.0);
}

QPixmap HnIconEngine::scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State /*state*/, qreal scale) {
  if (size.isEmpty() || scale <= 0 || scale > 8) {
    return {};
  }
  const QSize pixels{(std::max)(1, qRound(size.width() * scale)), (std::max)(1, qRound(size.height() * scale))};
  if (pixels.width() > 4096 || pixels.height() > 4096) {
    return {};
  }
  const auto asset = logical_extent_ > 0
                         ? IconThemeResolver::resolveAssetForLogicalExtent(name_, pixels, logical_extent_)
                         : IconThemeResolver::resolveAsset(name_, size, scale);
  if (asset.path.isEmpty()) {
    return {};
  }
  QImage image;
  if (asset.path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
    image =
        IconRenderer::renderSvg(asset.bytes, pixels, colorsForMode(mode), name_.endsWith(QStringLiteral("-symbolic")));
  } else {
    // Keep large raster icons usable when their bytes exceed the cache's read limit.
    const QImage decoded = asset.bytes.isEmpty() ? QImage{asset.path} : QImage::fromData(asset.bytes);
    image = decoded.scaled(pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (!image.isNull() && name_.endsWith(QStringLiteral("-symbolic"))) {
      QPainter painter{&image};
      painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
      painter.fillRect(image.rect(), colorsForMode(mode).text);
    }
  }
  if (image.isNull()) {
    return {};
  }
  image.setDevicePixelRatio(scale);
  return QPixmap::fromImage(image);
}

QString HnIconEngine::iconName() { return name_; }

bool HnIconEngine::isNull() { return IconThemeResolver::resolveIconPath(name_).isEmpty(); }

}  // namespace Holonight
