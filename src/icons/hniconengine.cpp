// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "hniconengine.h"

#include "appearance_runtime.h"
#include "iconrenderer.h"
#include "iconthemeresolver_p.h"
#include "themeresolver.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPalette>
#include <QPixmap>

#include <algorithm>
#include <array>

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

// Adjacent item delegates often paint the same small SVG. Resolve the asset
// and live palette first so theme, file and color changes remain observable.
QImage renderIcon(const ResolvedIcon& asset, QSize pixels, const IconSemanticColors& colors) {
  const bool symbolic = asset.name.endsWith(QStringLiteral("-symbolic"));
  if (pixels.width() > 128 || pixels.height() > 128 || asset.revision.isEmpty() ||
      !asset.path.endsWith(QStringLiteral(".svg"), Qt::CaseInsensitive)) {
    return IconRenderer::renderImage(asset.path, asset.bytes, pixels, colors, true, symbolic);
  }

  struct Entry {
    QByteArray revision;
    std::array<QColor, 8> roles;
    bool symbolic;
    QImage image;
  };
  static thread_local Entry last{};
  const std::array roles{
      colors.text,     colors.highlight, colors.positive,   colors.neutral,
      colors.negative, colors.accent,    colors.background, colors.highlightedText,
  };
  if (last.image.size() != pixels || last.revision != asset.revision || last.symbolic != symbolic ||
      last.roles != roles) {
    last = {
        .revision = asset.revision,
        .roles = roles,
        .symbolic = symbolic,
        .image = IconRenderer::renderImage(asset.path, asset.bytes, pixels, colors, true, symbolic),
    };
  }
  return last.image;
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
  const auto asset = resolve(size, scale);
  if (asset.path.isEmpty()) {
    return {};
  }
  QImage image = renderIcon(asset, pixels, colorsForMode(mode));
  if (image.isNull()) {
    return {};
  }
  image.setDevicePixelRatio(scale);
  return QPixmap::fromImage(image);
}

ResolvedIcon HnIconEngine::resolve(QSize size, qreal scale) const {
  if (name_.contains(QLatin1Char('/')) || name_.contains(QLatin1Char(':'))) {
    return sourceAsset(name_);
  }
  if (logical_extent_ > 0) {
    return IconThemeContext::current().resolve(name_, size * scale, 1, logical_extent_);
  }
  return IconThemeResolver::resolve(name_, size, scale);
}

QString HnIconEngine::iconName() { return resolve({24, 24}, 1).name; }

bool HnIconEngine::isNull() { return !resolve({24, 24}, 1).isValid(); }

}  // namespace Holonight
