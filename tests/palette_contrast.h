// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include <QColor>

#include <algorithm>
#include <cmath>

inline double linearize(double val) { return val <= 0.04045 ? val / 12.92 : std::pow((val + 0.055) / 1.055, 2.4); }

inline double relativeLuminance(const QColor& col) {
  return (0.2126 * linearize(col.redF())) + (0.7152 * linearize(col.greenF())) + (0.0722 * linearize(col.blueF()));
}

inline double contrastRatio(const QColor& fgColor, const QColor& bgColor) {
  const double lum1 = relativeLuminance(fgColor);
  const double lum2 = relativeLuminance(bgColor);
  return ((std::max)(lum1, lum2) + 0.05) / ((std::min)(lum1, lum2) + 0.05);
}
