// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "holonight/palette.h"

#include <algorithm>
#include <cmath>

namespace Holonight::detail {
// Keep Quick-only calculations local to the plugin, even when the process
// already loaded an older appearance runtime with the same library name.
inline double linear(int channel) {
  const double normalized = channel / 255.0;
  return normalized <= 0.04045 ? normalized / 12.92 : std::pow((normalized + 0.055) / 1.055, 2.4);
}

inline double luminance(const QColor& color) {
  return (0.2126 * linear(color.red())) + (0.7152 * linear(color.green())) + (0.0722 * linear(color.blue()));
}

inline double contrast(double first, double second) {
  return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

inline constexpr double kTextContrast = 4.5;

inline QColor selectionForeground(const ColorTokens& tokens) {
  // Use one foreground throughout the interaction, including the strongest tint.
  for (const auto& surface : {tokens.background, tokens.surface, tokens.surfaceElevated, tokens.surfaceRaised}) {
    const auto blend = [](int base, int accent) { return qRound(0.76 * base + 0.24 * accent); };
    const QColor pressed{blend(surface.red(), tokens.primary.red()), blend(surface.green(), tokens.primary.green()),
                         blend(surface.blue(), tokens.primary.blue())};
    if (contrast(luminance(tokens.textPrimary), luminance(pressed)) < kTextContrast) {
      return luminance(tokens.textPrimary) > luminance(surface) ? Qt::white : Qt::black;
    }
  }
  return tokens.textPrimary;
}

QColor interactionFill(const QColor& base, const QColor& text, bool pressed);
ColorTokens schemeDefaults(ThemeSchemeKind scheme);
void finalizeAccent(ColorTokens& tok);
}  // namespace Holonight::detail
