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

struct Oklab {
  double lightness;  // 0 to 100 for elevation and interaction comparisons.
  double a;
  double b;
};

inline Oklab oklab(const QColor& color) {
  const double linearRed = linearize(color.redF());
  const double linearGreen = linearize(color.greenF());
  const double linearBlue = linearize(color.blueF());
  const double cubeRootL =
      std::cbrt((0.4122214708 * linearRed) + (0.5363325363 * linearGreen) + (0.0514459929 * linearBlue));
  const double cubeRootM =
      std::cbrt((0.2119034982 * linearRed) + (0.6806995451 * linearGreen) + (0.1073969566 * linearBlue));
  const double cubeRootS =
      std::cbrt((0.0883024619 * linearRed) + (0.2817188376 * linearGreen) + (0.6299787005 * linearBlue));
  return {
      .lightness = 100 * ((0.2104542553 * cubeRootL) + (0.793617785 * cubeRootM) - (0.0040720468 * cubeRootS)),
      .a = (1.9779984951 * cubeRootL) - (2.428592205 * cubeRootM) + (0.4505937099 * cubeRootS),
      .b = (0.0259040371 * cubeRootL) + (0.7827717662 * cubeRootM) - (0.808675766 * cubeRootS),
  };
}
