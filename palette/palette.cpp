// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonight/palette.h"

#include "palette_p.h"

#include <QString>

#include <algorithm>
#include <cmath>

namespace Holonight {

namespace {

double linear(int channel) {
  const double normalized = channel / 255.0;
  return normalized <= 0.04045 ? normalized / 12.92 : std::pow((normalized + 0.055) / 1.055, 2.4);
}

double luminance(const QColor& color) {
  return (0.2126 * linear(color.red())) + (0.7152 * linear(color.green())) + (0.0722 * linear(color.blue()));
}

double contrast(double first, double second) {
  return (std::max(first, second) + 0.05) / (std::min(first, second) + 0.05);
}

constexpr double kTextContrast = 4.5;

// Moving L while scaling both OKLab opponent channels by the same factor
// preserves OKLCH hue. Reduce chroma only when the target leaves sRGB.
QColor shifted(const QColor& base, double delta) {
  const double linearRed = linear(base.red());
  const double linearGreen = linear(base.green());
  const double linearBlue = linear(base.blue());
  const double cubeRootL =
      std::cbrt((0.4122214708 * linearRed) + (0.5363325363 * linearGreen) + (0.0514459929 * linearBlue));
  const double cubeRootM =
      std::cbrt((0.2119034982 * linearRed) + (0.6806995451 * linearGreen) + (0.1073969566 * linearBlue));
  const double cubeRootS =
      std::cbrt((0.0883024619 * linearRed) + (0.2817188376 * linearGreen) + (0.6299787005 * linearBlue));
  const double lightness = (0.2104542553 * cubeRootL) + (0.793617785 * cubeRootM) - (0.0040720468 * cubeRootS);
  const double target = lightness + delta;
  if (target <= 0 || target >= 1) {
    return {};
  }

  double low = 0;
  double high = 1;
  QColor result;
  for (int i = 0; i < 13; ++i) {
    const double scale = i == 0 ? 1 : (low + high) / 2;
    auto channel = [&](double component) {
      const double value = target + (scale * (component - lightness));
      return value * value * value;
    };
    const double shiftedL = channel(cubeRootL);
    const double shiftedM = channel(cubeRootM);
    const double shiftedS = channel(cubeRootS);
    const double red = (4.0767416621 * shiftedL) - (3.3077115913 * shiftedM) + (0.2309699292 * shiftedS);
    const double green = (-1.2684380046 * shiftedL) + (2.6097574011 * shiftedM) - (0.3413193965 * shiftedS);
    const double blue = (-0.0041960863 * shiftedL) - (0.7034186147 * shiftedM) + (1.707614701 * shiftedS);
    if (std::min({red, green, blue}) < 0 || std::max({red, green, blue}) > 1) {
      high = scale;
      continue;
    }
    auto encode = [](double value) {
      return qRound(255 * (value <= 0.0031308 ? 12.92 * value : (1.055 * std::pow(value, 1 / 2.4)) - 0.055));
    };
    result = QColor(encode(red), encode(green), encode(blue), base.alpha());
    if (i == 0) {
      break;
    }
    low = scale;
  }
  return result;
}

QColor colorWithAlpha(QColor color, int alpha) {
  color.setAlpha(alpha);
  return color;
}

QColor colorWithAlpha(const QString& value, int alpha) { return colorWithAlpha(QColor{value}, alpha); }

ColorTokens holoNightDarkTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#0C1118")};
  tok.surface = QColor{QStringLiteral("#131A24")};
  tok.surfaceElevated = QColor{QStringLiteral("#18212D")};
  tok.surfaceRaised = QColor{QStringLiteral("#1E2836")};
  tok.surfaceHover = QColor{QStringLiteral("#253243")};
  tok.surfaceInverse = QColor{QStringLiteral("#F3F6FA")};

  tok.textPrimary = QColor{QStringLiteral("#E7EDF5")};
  tok.textSecondary = QColor{QStringLiteral("#C5D0DE")};
  tok.textMuted = QColor{QStringLiteral("#8D99AD")};
  tok.textDisabled = QColor{QStringLiteral("#5B6678")};
  tok.textInverse = QColor{QStringLiteral("#0F141C")};

  tok.primary = QColor{QStringLiteral("#3A81F2")};
  tok.onPrimary = QColor{QStringLiteral("#081018")};

  tok.borderSubtle = QColor{QStringLiteral("#263241")};
  tok.borderPassive = QColor{QStringLiteral("#36465A")};
  tok.borderStrong = QColor{QStringLiteral("#53677F")};
  tok.borderFocus = QColor{QStringLiteral("#56D7FF")};
  tok.borderHover = colorWithAlpha(tok.borderFocus, 0x55);
  tok.borderActive = QColor{QStringLiteral("#3A81F2")};
  tok.borderUrgent = QColor{QStringLiteral("#FF526F")};

  tok.accentCyan = QColor{QStringLiteral("#56D7FF")};
  tok.accentBlue = QColor{QStringLiteral("#3A81F2")};
  tok.accentViolet = QColor{QStringLiteral("#8A73FF")};
  tok.brandForeground = QColor{QStringLiteral("#907FFF")};
  tok.accentYellow = QColor{QStringLiteral("#F8B83B")};

  tok.glowCyanSoft = colorWithAlpha(tok.accentCyan, 0x33);
  tok.glowBlueSoft = colorWithAlpha(tok.accentBlue, 0x30);
  tok.glowVioletSoft = colorWithAlpha(tok.accentViolet, 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#000000"), 0x88);
  tok.glassTint = colorWithAlpha(tok.surfaceElevated, 0xd8);
  tok.hoverOverlay = colorWithAlpha(tok.accentCyan, 0x12);
  tok.pressedOverlay = colorWithAlpha(tok.accentCyan, 0x22);
  tok.disabledOverlay = colorWithAlpha(tok.background, 0x80);
  tok.focusRing = QColor{QStringLiteral("#56D7FF")};
  tok.shadow = QColor{0x00, 0x00, 0x00};

  tok.error = QColor{QStringLiteral("#FF526F")};
  tok.warning = QColor{QStringLiteral("#F8B83B")};
  tok.success = QColor{QStringLiteral("#50D66A")};
  tok.onError = QColor{QStringLiteral("#081018")};

  tok.workspaceOccupied = QColor{QStringLiteral("#18212D")};
  tok.workspaceActive = QColor{QStringLiteral("#202B39")};

  tok.ansiBlack = QColor{QStringLiteral("#1A222D")};
  tok.ansiRed = QColor{QStringLiteral("#E94E6A")};
  tok.ansiGreen = QColor{QStringLiteral("#4AD572")};
  tok.ansiYellow = QColor{QStringLiteral("#F3B538")};
  tok.ansiBlue = QColor{QStringLiteral("#3A81F2")};
  tok.ansiMagenta = QColor{QStringLiteral("#9671FF")};
  tok.ansiCyan = QColor{QStringLiteral("#56D7FF")};
  tok.ansiWhite = QColor{QStringLiteral("#DCE6F2")};
  tok.ansiBrightBlack = QColor{QStringLiteral("#4B5B70")};
  tok.ansiBrightRed = QColor{QStringLiteral("#FF7790")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#78F593")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#FFD066")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#67A4FF")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#B594FF")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#8EE8FF")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#FFFFFF")};

  return tok;
}

ColorTokens holoNightLightTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#E7EEF5")};
  tok.surface = QColor{QStringLiteral("#F0F4F9")};
  tok.surfaceElevated = QColor{QStringLiteral("#F7FAFD")};
  tok.surfaceRaised = QColor{QStringLiteral("#FFFFFF")};
  tok.surfaceHover = QColor{QStringLiteral("#E2EBF5")};
  tok.surfaceInverse = QColor{QStringLiteral("#121922")};

  tok.textPrimary = QColor{QStringLiteral("#1B2533")};
  tok.textSecondary = QColor{QStringLiteral("#435164")};
  tok.textMuted = QColor{QStringLiteral("#6F7D91")};
  tok.textDisabled = QColor{QStringLiteral("#A7B1BF")};
  tok.textInverse = QColor{QStringLiteral("#EEF3F8")};

  tok.primary = QColor{QStringLiteral("#3E7BDB")};
  tok.onPrimary = QColor{QStringLiteral("#FFFFFF")};

  tok.borderSubtle = QColor{QStringLiteral("#D6DEE8")};
  tok.borderPassive = QColor{QStringLiteral("#B7C3D2")};
  tok.borderStrong = QColor{QStringLiteral("#8898AB")};
  tok.borderFocus = QColor{QStringLiteral("#00A8D8")};
  tok.borderHover = colorWithAlpha(tok.borderFocus, 0x33);
  tok.borderActive = QColor{QStringLiteral("#3E7BDB")};
  tok.borderUrgent = QColor{QStringLiteral("#D84A68")};

  tok.accentCyan = QColor{QStringLiteral("#00A8D8")};
  tok.accentBlue = QColor{QStringLiteral("#3E7BDB")};
  tok.accentViolet = QColor{QStringLiteral("#7566D4")};
  tok.brandForeground = QColor{QStringLiteral("#685BBD")};
  tok.accentYellow = QColor{QStringLiteral("#C38A1C")};

  tok.glowCyanSoft = colorWithAlpha(tok.accentCyan, 0x33);
  tok.glowBlueSoft = colorWithAlpha(tok.accentBlue, 0x30);
  tok.glowVioletSoft = colorWithAlpha(tok.accentViolet, 0x30);
  tok.scrim = colorWithAlpha(tok.textPrimary, 0x99);
  tok.glassTint = colorWithAlpha(tok.surfaceRaised, 0xcc);
  tok.hoverOverlay = colorWithAlpha(tok.accentCyan, 0x12);
  tok.pressedOverlay = colorWithAlpha(tok.accentCyan, 0x22);
  tok.disabledOverlay = colorWithAlpha(tok.background, 0x80);
  tok.focusRing = QColor{QStringLiteral("#00A8D8")};
  tok.shadow = QColor{0x00, 0x00, 0x00};

  tok.error = QColor{QStringLiteral("#D84A68")};
  tok.warning = QColor{QStringLiteral("#C38A1C")};
  tok.success = QColor{QStringLiteral("#3E9449")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};

  tok.workspaceOccupied = QColor{QStringLiteral("#DCE5F0")};
  tok.workspaceActive = QColor{QStringLiteral("#CFDCEB")};

  tok.ansiBlack = QColor{QStringLiteral("#3B4554")};
  tok.ansiRed = QColor{QStringLiteral("#D94C67")};
  tok.ansiGreen = QColor{QStringLiteral("#3E964A")};
  tok.ansiYellow = QColor{QStringLiteral("#B97C00")};
  tok.ansiBlue = QColor{QStringLiteral("#3E7BDB")};
  tok.ansiMagenta = QColor{QStringLiteral("#7566D4")};
  tok.ansiCyan = QColor{QStringLiteral("#009CC8")};
  tok.ansiWhite = QColor{QStringLiteral("#F5F7FA")};
  tok.ansiBrightBlack = QColor{QStringLiteral("#7A8698")};
  tok.ansiBrightRed = QColor{QStringLiteral("#E86C84")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#56B867")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#D89A25")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#5E97ED")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#9587EA")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#1DB8E5")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#FFFFFF")};

  return tok;
}

ColorTokens catppuccinMochaTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#11111B")};
  tok.surface = QColor{QStringLiteral("#181825")};
  tok.surfaceElevated = QColor{QStringLiteral("#1E1E2E")};
  tok.surfaceRaised = QColor{QStringLiteral("#252638")};
  tok.surfaceHover = QColor{QStringLiteral("#45475A")};
  tok.surfaceInverse = QColor{QStringLiteral("#EFF1F5")};

  tok.textPrimary = QColor{QStringLiteral("#CDD6F4")};
  tok.textSecondary = QColor{QStringLiteral("#BAC2DE")};
  tok.textMuted = QColor{QStringLiteral("#A6ADC8")};
  tok.textDisabled = QColor{QStringLiteral("#6C7086")};
  tok.textInverse = QColor{QStringLiteral("#4C4F69")};

  tok.primary = QColor{QStringLiteral("#89B4FA")};
  tok.onPrimary = QColor{QStringLiteral("#11111B")};

  tok.borderSubtle = QColor{QStringLiteral("#313244")};
  tok.borderPassive = QColor{QStringLiteral("#6C7086")};
  tok.borderStrong = QColor{QStringLiteral("#7F849C")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#89DCEB"), 0x55);
  tok.borderFocus = QColor{QStringLiteral("#B4BEFE")};
  tok.borderActive = QColor{QStringLiteral("#89B4FA")};
  tok.borderUrgent = QColor{QStringLiteral("#F38BA8")};

  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#89DCEB"), 0x33);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#89B4FA"), 0x30);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#CBA6F7"), 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#000000"), 0x88);
  tok.glassTint = colorWithAlpha(QStringLiteral("#181825"), 0xd8);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#89DCEB"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#89DCEB"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#11111B"), 0x80);
  tok.focusRing = QColor{QStringLiteral("#B4BEFE")};
  tok.shadow = QColor{0x00, 0x00, 0x00};

  tok.error = QColor{QStringLiteral("#F38BA8")};
  tok.warning = QColor{QStringLiteral("#F9E2AF")};
  tok.success = QColor{QStringLiteral("#A6E3A1")};
  tok.onError = QColor{QStringLiteral("#11111B")};

  tok.accentCyan = QColor{QStringLiteral("#89DCEB")};
  tok.accentBlue = QColor{QStringLiteral("#89B4FA")};
  tok.accentViolet = QColor{QStringLiteral("#CBA6F7")};
  tok.brandForeground = QColor{QStringLiteral("#CBA6F7")};
  tok.accentYellow = QColor{QStringLiteral("#F9E2AF")};

  tok.workspaceOccupied = QColor{QStringLiteral("#1E1E2E")};
  tok.workspaceActive = QColor{QStringLiteral("#313244")};

  tok.ansiBlack = tok.background;
  tok.ansiRed = tok.error;
  tok.ansiGreen = tok.success;
  tok.ansiYellow = tok.warning;
  tok.ansiBlue = tok.primary;
  tok.ansiMagenta = tok.accentViolet;
  tok.ansiCyan = tok.accentCyan;
  tok.ansiWhite = tok.textPrimary;
  tok.ansiBrightBlack = tok.textDisabled;
  tok.ansiBrightRed = QColor{QStringLiteral("#F5A6BD")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#B9F2B3")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#FAE8C1")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#A5C9FF")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#DAB9FF")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#A6E9F2")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#F5E0DC")};

  return tok;
}

ColorTokens catppuccinLatteTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#EFF1F5")};
  tok.surface = QColor{QStringLiteral("#E4E7ED")};
  tok.surfaceElevated = QColor{QStringLiteral("#D8DCE6")};
  tok.surfaceRaised = QColor{QStringLiteral("#CED2DE")};
  tok.surfaceHover = QColor{QStringLiteral("#ACB0BE")};
  tok.surfaceInverse = QColor{QStringLiteral("#11111B")};

  tok.textPrimary = QColor{QStringLiteral("#4C4F69")};
  tok.textSecondary = QColor{QStringLiteral("#5C5F77")};
  tok.textMuted = QColor{QStringLiteral("#6C6F85")};
  tok.textDisabled = QColor{QStringLiteral("#9CA0B0")};
  tok.textInverse = QColor{QStringLiteral("#CDD6F4")};

  tok.primary = QColor{QStringLiteral("#1E66F5")};
  tok.onPrimary = QColor{QStringLiteral("#FFFFFF")};

  tok.borderSubtle = QColor{QStringLiteral("#CCD0DA")};
  tok.borderPassive = QColor{QStringLiteral("#9CA0B0")};
  tok.borderStrong = QColor{QStringLiteral("#8C8FA1")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#04A5E5"), 0x33);
  tok.borderFocus = QColor{QStringLiteral("#7287FD")};
  tok.borderActive = QColor{QStringLiteral("#1E66F5")};
  tok.borderUrgent = QColor{QStringLiteral("#D20F39")};

  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#04A5E5"), 0x33);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#1E66F5"), 0x30);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#8839EF"), 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#4C4F69"), 0x99);
  tok.glassTint = colorWithAlpha(QStringLiteral("#EFF1F5"), 0xcc);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#04A5E5"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#04A5E5"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#EFF1F5"), 0x80);
  tok.focusRing = QColor{QStringLiteral("#7287FD")};
  tok.shadow = QColor{0x00, 0x00, 0x00};

  tok.error = QColor{QStringLiteral("#D20F39")};
  tok.warning = QColor{QStringLiteral("#DF8E1D")};
  tok.success = QColor{QStringLiteral("#40A02B")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};

  tok.accentCyan = QColor{QStringLiteral("#04A5E5")};
  tok.accentBlue = QColor{QStringLiteral("#1E66F5")};
  tok.accentViolet = QColor{QStringLiteral("#8839EF")};
  tok.brandForeground = QColor{QStringLiteral("#642AB0")};
  tok.accentYellow = QColor{QStringLiteral("#DF8E1D")};

  tok.workspaceOccupied = QColor{QStringLiteral("#CCD0DA")};
  tok.workspaceActive = QColor{QStringLiteral("#BCC0CC")};

  tok.ansiBlack = QColor{QStringLiteral("#DCE0E8")};
  tok.ansiRed = tok.error;
  tok.ansiGreen = tok.success;
  tok.ansiYellow = tok.warning;
  tok.ansiBlue = tok.primary;
  tok.ansiMagenta = tok.accentViolet;
  tok.ansiCyan = tok.accentCyan;
  tok.ansiWhite = tok.textPrimary;
  tok.ansiBrightBlack = tok.textDisabled;
  tok.ansiBrightRed = QColor{QStringLiteral("#E64553")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#179299")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#FE640B")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#209FB5")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#EA76CB")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#04A5E5")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#4C4F69")};

  return tok;
}

ColorTokens tokyoNightStormTokens() {
  ColorTokens tok;

  tok.background = QColor{0x10, 0x13, 0x1f};  // #10131f
  tok.surface = QColor{0x16, 0x19, 0x25};     // #161925
  tok.surfaceElevated = QColor{0x1e, 0x1f, 0x2a};
  tok.surfaceRaised = QColor{0x21, 0x25, 0x38};
  tok.surfaceHover = QColor{0x1e, 0x22, 0x33};    // #1e2233
  tok.surfaceInverse = QColor{0x0d, 0x11, 0x17};  // #0d1117

  tok.textPrimary = QColor{0xc0, 0xca, 0xf5};    // #c0caf5
  tok.textSecondary = QColor{0xa9, 0xb1, 0xd6};  // #a9b1d6
  tok.textMuted = QColor{0x56, 0x5f, 0x89};      // #565f89
  tok.textDisabled = QColor{0x3b, 0x3f, 0x58};   // #3b3f58
  tok.textInverse = QColor{0xc0, 0xca, 0xf5};    // #c0caf5

  tok.primary = QColor{0x7a, 0xa2, 0xf7};    // #7aa2f7
  tok.onPrimary = QColor{0x1a, 0x1b, 0x26};  // #1a1b26  dark text on selection fill

  tok.borderSubtle = QColor{0x2f, 0x35, 0x4d};       // #2f354d
  tok.borderPassive = QColor{0x56, 0x5f, 0x89};      // #565f89  passive frame border
  tok.borderStrong = QColor{0x7c, 0x86, 0xb8};       // #7c86b8
  tok.borderHover = QColor{0x7d, 0xcf, 0xff, 0x4d};  // #7dcfff ~30%  hover-state border
  tok.borderFocus = QColor{0x00, 0xe0, 0xff};        // #00e0ff  keyboard focus ring
  tok.borderActive = QColor{0x7a, 0xa2, 0xf7};       // #7aa2f7  selected/active border
  tok.borderUrgent = QColor{0xf7, 0x76, 0x8e};       // #f7768e  critical/error border

  tok.glowCyanSoft = QColor{0x00, 0xe0, 0xff, 0x33};
  tok.glowBlueSoft = QColor{0x7a, 0xa2, 0xf7, 0x33};
  tok.glowVioletSoft = QColor{0xbb, 0x9a, 0xf7, 0x33};
  tok.scrim = QColor{0x00, 0x00, 0x00, 0x99};
  tok.glassTint = QColor{0x16, 0x19, 0x25, 0xcc};
  tok.hoverOverlay = QColor{0x00, 0xe0, 0xff, 0x1a};
  tok.pressedOverlay = QColor{0x00, 0xe0, 0xff, 0x26};
  tok.disabledOverlay = QColor{0x10, 0x13, 0x1f, 0x80};
  tok.focusRing = QColor{0x00, 0xe0, 0xff};  // #00e0ff
  tok.shadow = QColor{0x00, 0x00, 0x00};     // #000000

  tok.error = QColor{0xf7, 0x76, 0x8e};    // #f7768e
  tok.warning = QColor{0xff, 0x9e, 0x64};  // #ff9e64
  tok.success = QColor{0x9e, 0xce, 0x6a};  // #9ece6a
  tok.onError = QColor{0x12, 0x16, 0x26};  // #121626

  tok.accentCyan = QColor{0x7d, 0xcf, 0xff};    // #7dcfff  primary neon accent
  tok.accentBlue = QColor{0x7a, 0xa2, 0xf7};    // #7aa2f7  secondary accent
  tok.accentViolet = QColor{0xbb, 0x9a, 0xf7};  // #bb9af7  tertiary accent/glow
  tok.brandForeground = QColor{QStringLiteral("#BB9AF7")};
  tok.accentYellow = QColor{0xe0, 0xaf, 0x68};  // #e0af68  warm accent/attention

  tok.workspaceOccupied = QColor{0x1f, 0x23, 0x35};  // #1f2335  occupied/urgent pill fill
  tok.workspaceActive = QColor{0x20, 0x26, 0x3a};    // #20263a  active pill fill

  tok.ansiBlack = tok.background;
  tok.ansiRed = tok.error;
  tok.ansiGreen = tok.success;
  tok.ansiYellow = tok.warning;
  tok.ansiBlue = tok.primary;
  tok.ansiMagenta = tok.accentViolet;
  tok.ansiCyan = tok.accentCyan;
  tok.ansiWhite = tok.textPrimary;
  tok.ansiBrightBlack = tok.textMuted;
  tok.ansiBrightRed = QColor{0xff, 0x8c, 0xa3};
  tok.ansiBrightGreen = QColor{0xb9, 0xf2, 0x7c};
  tok.ansiBrightYellow = QColor{0xff, 0xc7, 0x77};
  tok.ansiBrightBlue = QColor{0x9a, 0xb8, 0xff};
  tok.ansiBrightMagenta = QColor{0xd7, 0xb0, 0xff};
  tok.ansiBrightCyan = QColor{0x9d, 0xe8, 0xff};
  tok.ansiBrightWhite = QColor{0xd5, 0xdc, 0xff};

  return tok;
}

ColorTokens tokyoNightDayTokens() {
  ColorTokens tok;

  tok.background = QColor{0xe9, 0xee, 0xf5};
  tok.surface = QColor{0xf1, 0xf4, 0xf9};
  tok.surfaceElevated = QColor{0xf8, 0xfa, 0xfd};
  tok.surfaceRaised = QColor{0xff, 0xff, 0xff};
  tok.surfaceHover = QColor{0xe3, 0xeb, 0xf5};
  tok.surfaceInverse = QColor{0x15, 0x18, 0x27};

  tok.textPrimary = QColor{0x1f, 0x23, 0x35};
  tok.textSecondary = QColor{0x3b, 0x42, 0x61};
  tok.textMuted = QColor{0x6b, 0x73, 0x94};
  tok.textDisabled = QColor{0xa7, 0xae, 0xc4};
  tok.textInverse = QColor{0xc0, 0xca, 0xf5};

  tok.primary = QColor{0x2f, 0x6f, 0xe4};
  tok.onPrimary = QColor{0xff, 0xff, 0xff};

  tok.borderSubtle = QColor{0xd6, 0xde, 0xec};
  tok.borderPassive = QColor{0xae, 0xb9, 0xcf};
  tok.borderStrong = QColor{0x7f, 0x8d, 0xad};
  tok.borderHover = QColor{0x00, 0x8f, 0xc7, 0x66};
  tok.borderFocus = QColor{0x00, 0xa6, 0xd6};
  tok.borderActive = QColor{0x2f, 0x6f, 0xe4};
  tok.borderUrgent = QColor{0xd9, 0x3f, 0x5c};

  tok.glowCyanSoft = QColor{0x00, 0xa6, 0xd6, 0x33};
  tok.glowBlueSoft = QColor{0x2f, 0x6f, 0xe4, 0x33};
  tok.glowVioletSoft = QColor{0x7b, 0x61, 0xd1, 0x33};
  tok.scrim = QColor{0x1f, 0x23, 0x35, 0x99};
  tok.glassTint = QColor{0xff, 0xff, 0xff, 0xcc};
  tok.hoverOverlay = QColor{0x00, 0xa6, 0xd6, 0x1a};
  tok.pressedOverlay = QColor{0x00, 0xa6, 0xd6, 0x26};
  tok.disabledOverlay = QColor{0xe9, 0xee, 0xf5, 0x80};
  tok.focusRing = QColor{0x00, 0xa6, 0xd6};
  tok.shadow = QColor{0x00, 0x00, 0x00};

  tok.error = QColor{0xd9, 0x3f, 0x5c};
  tok.warning = QColor{0xc4, 0x7a, 0x1c};
  tok.success = QColor{0x4d, 0x8f, 0x31};
  tok.onError = QColor{0xff, 0xff, 0xff};

  tok.accentCyan = QColor{0x00, 0x8f, 0xc7};
  tok.accentBlue = QColor{0x2f, 0x6f, 0xe4};
  tok.accentViolet = QColor{0x7b, 0x61, 0xd1};
  tok.brandForeground = QColor{QStringLiteral("#7059BF")};
  tok.accentYellow = QColor{0xb8, 0x79, 0x00};

  tok.workspaceOccupied = QColor{0xdc, 0xe5, 0xf0};
  tok.workspaceActive = QColor{0xcf, 0xdc, 0xeb};

  tok.ansiBlack = QColor{0xd6, 0xde, 0xec};
  tok.ansiRed = QColor{0xd9, 0x3f, 0x5c};
  tok.ansiGreen = QColor{0x4d, 0x8f, 0x31};
  tok.ansiYellow = QColor{0xb8, 0x79, 0x00};
  tok.ansiBlue = QColor{0x2f, 0x6f, 0xe4};
  tok.ansiMagenta = QColor{0x7b, 0x61, 0xd1};
  tok.ansiCyan = QColor{0x00, 0x8f, 0xc7};
  tok.ansiWhite = QColor{0x1f, 0x23, 0x35};
  tok.ansiBrightBlack = QColor{0x8c, 0x96, 0xad};
  tok.ansiBrightRed = QColor{0xb9, 0x1f, 0x3d};
  tok.ansiBrightGreen = QColor{0x36, 0x75, 0x1f};
  tok.ansiBrightYellow = QColor{0x94, 0x62, 0x00};
  tok.ansiBrightBlue = QColor{0x1e, 0x55, 0xc8};
  tok.ansiBrightMagenta = QColor{0x66, 0x48, 0xc3};
  tok.ansiBrightCyan = QColor{0x00, 0x76, 0xa6};
  tok.ansiBrightWhite = QColor{0x10, 0x13, 0x1f};

  return tok;
}

ColorTokens gruvboxEmberTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#1d2021")};
  tok.surface = QColor{QStringLiteral("#282828")};
  tok.surfaceElevated = QColor{QStringLiteral("#35312F")};
  tok.surfaceRaised = QColor{QStringLiteral("#423B37")};
  tok.surfaceHover = QColor{QStringLiteral("#665c54")};
  tok.surfaceInverse = QColor{QStringLiteral("#f9f5d7")};

  tok.textPrimary = QColor{QStringLiteral("#fbf1c7")};
  tok.textSecondary = QColor{QStringLiteral("#ebdbb2")};
  tok.textMuted = QColor{QStringLiteral("#bdae93")};
  tok.textDisabled = QColor{QStringLiteral("#928374")};
  tok.textInverse = QColor{QStringLiteral("#282828")};

  tok.primary = QColor{QStringLiteral("#8ec07c")};
  tok.onPrimary = QColor{QStringLiteral("#1d2021")};

  tok.borderSubtle = QColor{QStringLiteral("#3c3836")};
  tok.borderPassive = QColor{QStringLiteral("#504945")};
  tok.borderStrong = QColor{QStringLiteral("#665c54")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#8ec07c"), 0x55);
  tok.borderFocus = QColor{QStringLiteral("#fabd2f")};
  tok.borderActive = QColor{QStringLiteral("#8ec07c")};
  tok.borderUrgent = QColor{QStringLiteral("#ff6550")};

  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#8ec07c"), 0x33);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#83a598"), 0x30);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#d3869b"), 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#000000"), 0x88);
  tok.glassTint = colorWithAlpha(QStringLiteral("#282828"), 0xd8);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#8ec07c"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#8ec07c"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#1d2021"), 0x80);
  tok.focusRing = QColor{QStringLiteral("#fabd2f")};
  tok.shadow = QColor{0, 0, 0};

  tok.error = QColor{QStringLiteral("#ff6550")};
  tok.warning = QColor{QStringLiteral("#fe8019")};
  tok.success = QColor{QStringLiteral("#b8bb26")};
  tok.onError = QColor{QStringLiteral("#1d2021")};

  tok.accentCyan = QColor{QStringLiteral("#8ec07c")};
  tok.accentBlue = QColor{QStringLiteral("#83a598")};
  tok.accentViolet = QColor{QStringLiteral("#d3869b")};
  tok.brandForeground = QColor{QStringLiteral("#E1AEBC")};
  tok.accentYellow = QColor{QStringLiteral("#fabd2f")};

  tok.workspaceOccupied = QColor{QStringLiteral("#3c3836")};
  tok.workspaceActive = QColor{QStringLiteral("#504945")};

  tok.ansiBlack = QColor{QStringLiteral("#282828")};
  tok.ansiRed = QColor{QStringLiteral("#cc241d")};
  tok.ansiGreen = QColor{QStringLiteral("#98971a")};
  tok.ansiYellow = QColor{QStringLiteral("#d79921")};
  tok.ansiBlue = QColor{QStringLiteral("#458588")};
  tok.ansiMagenta = QColor{QStringLiteral("#b16286")};
  tok.ansiCyan = QColor{QStringLiteral("#689d6a")};
  tok.ansiWhite = QColor{QStringLiteral("#a89984")};
  tok.ansiBrightBlack = QColor{QStringLiteral("#928374")};
  tok.ansiBrightRed = QColor{QStringLiteral("#fb4934")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#b8bb26")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#fabd2f")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#83a598")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#d3869b")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#8ec07c")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#fbf1c7")};

  return tok;
}

ColorTokens gruvboxSolTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#f9f5d7")};
  tok.surface = QColor{QStringLiteral("#F5EBC1")};
  tok.surfaceElevated = QColor{QStringLiteral("#EFDFB6")};
  tok.surfaceRaised = QColor{QStringLiteral("#E4D3B0")};
  tok.surfaceHover = QColor{QStringLiteral("#bdae93")};
  tok.surfaceInverse = QColor{QStringLiteral("#1d2021")};

  tok.textPrimary = QColor{QStringLiteral("#282828")};
  tok.textSecondary = QColor{QStringLiteral("#3c3836")};
  tok.textMuted = QColor{QStringLiteral("#665c54")};
  tok.textDisabled = QColor{QStringLiteral("#928374")};
  tok.textInverse = QColor{QStringLiteral("#fbf1c7")};

  tok.primary = QColor{QStringLiteral("#076678")};
  tok.onPrimary = QColor{QStringLiteral("#ffffff")};

  tok.borderSubtle = QColor{QStringLiteral("#ebdbb2")};
  tok.borderPassive = QColor{QStringLiteral("#d5c4a1")};
  tok.borderStrong = QColor{QStringLiteral("#bdae93")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#458588"), 0x33);
  tok.borderFocus = QColor{QStringLiteral("#9e3202")};
  tok.borderActive = QColor{QStringLiteral("#076678")};
  tok.borderUrgent = QColor{QStringLiteral("#9d0006")};

  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#427b58"), 0x33);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#076678"), 0x30);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#8f3f71"), 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#282828"), 0x99);
  tok.glassTint = colorWithAlpha(QStringLiteral("#ffffff"), 0xcc);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#458588"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#458588"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#f9f5d7"), 0x80);
  tok.focusRing = QColor{QStringLiteral("#9e3202")};
  tok.shadow = QColor{0, 0, 0};

  tok.error = QColor{QStringLiteral("#9d0006")};
  tok.warning = QColor{QStringLiteral("#9e3202")};
  tok.success = QColor{QStringLiteral("#736e0f")};
  tok.onError = QColor{QStringLiteral("#ffffff")};

  tok.accentCyan = QColor{QStringLiteral("#427b58")};
  tok.accentBlue = QColor{QStringLiteral("#076678")};
  tok.accentViolet = QColor{QStringLiteral("#8f3f71")};
  tok.brandForeground = QColor{QStringLiteral("#7F3865")};
  tok.accentYellow = QColor{QStringLiteral("#b57614")};

  tok.workspaceOccupied = QColor{QStringLiteral("#ebdbb2")};
  tok.workspaceActive = QColor{QStringLiteral("#d5c4a1")};

  tok.ansiBlack = QColor{QStringLiteral("#fbf1c7")};
  tok.ansiRed = QColor{QStringLiteral("#9d0006")};
  tok.ansiGreen = QColor{QStringLiteral("#79740e")};
  tok.ansiYellow = QColor{QStringLiteral("#b57614")};
  tok.ansiBlue = QColor{QStringLiteral("#076678")};
  tok.ansiMagenta = QColor{QStringLiteral("#8f3f71")};
  tok.ansiCyan = QColor{QStringLiteral("#427b58")};
  tok.ansiWhite = QColor{QStringLiteral("#3c3836")};
  tok.ansiBrightBlack = QColor{QStringLiteral("#928374")};
  tok.ansiBrightRed = QColor{QStringLiteral("#cc241d")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#98971a")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#d79921")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#458588")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#b16286")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#689d6a")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#282828")};

  return tok;
}

ColorTokens holoNightCyberDTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#080B12")};
  tok.surface = QColor{QStringLiteral("#0D1119")};
  tok.surfaceElevated = QColor{QStringLiteral("#131821")};
  tok.surfaceRaised = QColor{QStringLiteral("#181E2D")};
  tok.surfaceHover = QColor{QStringLiteral("#151B2B")};
  tok.surfaceInverse = QColor{QStringLiteral("#05070D")};

  tok.textPrimary = QColor{QStringLiteral("#E6ECFF")};
  tok.textSecondary = QColor{QStringLiteral("#A0A8C8")};
  tok.textMuted = QColor{QStringLiteral("#6B7596")};
  tok.textDisabled = QColor{QStringLiteral("#424A63")};
  tok.textInverse = QColor{QStringLiteral("#E6ECFF")};

  tok.primary = QColor{QStringLiteral("#39D5FF")};
  tok.onPrimary = QColor{QStringLiteral("#05070D")};

  tok.borderSubtle = QColor{QStringLiteral("#18202F")};
  tok.borderPassive = QColor{QStringLiteral("#1F2A44")};
  tok.borderStrong = QColor{QStringLiteral("#36406A")};
  tok.borderHover = QColor{0x39, 0xD5, 0xFF, 0x4D};
  tok.borderFocus = QColor{QStringLiteral("#00E1FF")};
  tok.borderActive = QColor{QStringLiteral("#39D5FF")};
  tok.borderUrgent = QColor{QStringLiteral("#F92838")};

  tok.glowCyanSoft = QColor{0x39, 0xD5, 0xFF, 0x40};
  tok.glowBlueSoft = QColor{0x6B, 0x4F, 0xE8, 0x40};
  tok.glowVioletSoft = QColor{0xB2, 0x6C, 0xFF, 0x40};
  tok.scrim = QColor{0x00, 0x00, 0x00, 0x99};
  tok.glassTint = QColor{0x0B, 0x0F, 0x17, 0xCC};
  tok.hoverOverlay = QColor{0x39, 0xD5, 0xFF, 0x1A};
  tok.pressedOverlay = QColor{0x39, 0xD5, 0xFF, 0x26};
  tok.disabledOverlay = QColor{0x08, 0x0B, 0x12, 0x80};
  tok.focusRing = QColor{QStringLiteral("#00E1FF")};
  tok.shadow = QColor{QStringLiteral("#000000")};

  tok.error = QColor{QStringLiteral("#F92838")};
  tok.warning = QColor{QStringLiteral("#FEA257")};
  tok.success = QColor{QStringLiteral("#10E169")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};

  tok.accentCyan = QColor{QStringLiteral("#39D5FF")};
  tok.accentBlue = QColor{QStringLiteral("#6B4FE8")};
  tok.accentViolet = QColor{QStringLiteral("#B26CFF")};
  tok.brandForeground = QColor{QStringLiteral("#B26CFF")};
  tok.accentYellow = QColor{QStringLiteral("#F4C56B")};

  tok.workspaceOccupied = QColor{QStringLiteral("#161C2E")};
  tok.workspaceActive = QColor{QStringLiteral("#1C2540")};

  return tok;
}

ColorTokens holoNightCyberLTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#EAF0F7")};
  tok.surface = QColor{QStringLiteral("#F2F5FB")};
  tok.surfaceElevated = QColor{QStringLiteral("#F8FAFD")};
  tok.surfaceRaised = QColor{QStringLiteral("#FFFFFF")};
  tok.surfaceHover = QColor{QStringLiteral("#E3E8F5")};
  tok.surfaceInverse = QColor{QStringLiteral("#0B0F17")};

  tok.textPrimary = QColor{QStringLiteral("#1A2138")};
  tok.textSecondary = QColor{QStringLiteral("#4A5578")};
  tok.textMuted = QColor{QStringLiteral("#7A85A8")};
  tok.textDisabled = QColor{QStringLiteral("#AEB6CE")};
  tok.textInverse = QColor{QStringLiteral("#E6ECFF")};

  tok.primary = QColor{QStringLiteral("#0E9BD6")};
  tok.onPrimary = QColor{QStringLiteral("#FFFFFF")};

  tok.borderSubtle = QColor{QStringLiteral("#DDE3F0")};
  tok.borderPassive = QColor{QStringLiteral("#C2CADE")};
  tok.borderStrong = QColor{QStringLiteral("#9AA3C0")};
  tok.borderHover = QColor{0x0E, 0x9B, 0xD6, 0x4D};
  tok.borderFocus = QColor{QStringLiteral("#008FC4")};
  tok.borderActive = QColor{QStringLiteral("#0E9BD6")};
  tok.borderUrgent = QColor{QStringLiteral("#E11D48")};

  tok.glowCyanSoft = QColor{0x0E, 0x9B, 0xD6, 0x33};
  tok.glowBlueSoft = QColor{0x6B, 0x4F, 0xE8, 0x33};
  tok.glowVioletSoft = QColor{0xB2, 0x6C, 0xFF, 0x33};
  tok.scrim = QColor{0x00, 0x00, 0x00, 0x59};
  tok.glassTint = QColor{0xFF, 0xFF, 0xFF, 0xCC};
  tok.hoverOverlay = QColor{0x0E, 0x9B, 0xD6, 0x14};
  tok.pressedOverlay = QColor{0x0E, 0x9B, 0xD6, 0x1F};
  tok.disabledOverlay = colorWithAlpha(tok.background, 0x99);
  tok.focusRing = QColor{QStringLiteral("#008FC4")};
  tok.shadow = QColor{QStringLiteral("#000000")};

  tok.error = QColor{QStringLiteral("#E11D48")};
  tok.warning = QColor{QStringLiteral("#C2710C")};
  tok.success = QColor{QStringLiteral("#0E9C56")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};

  tok.accentCyan = QColor{QStringLiteral("#0E9BD6")};
  tok.accentBlue = QColor{QStringLiteral("#5538D6")};
  tok.accentViolet = QColor{QStringLiteral("#8B3FE0")};
  tok.brandForeground = QColor{QStringLiteral("#893EDC")};
  tok.accentYellow = QColor{QStringLiteral("#B8862A")};

  tok.workspaceOccupied = QColor{QStringLiteral("#DEE3F3")};
  tok.workspaceActive = QColor{QStringLiteral("#D2D8EC")};

  return tok;
}

ColorTokens holoNightDraculaTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#21222C")};
  tok.surface = QColor{QStringLiteral("#282A36")};
  tok.surfaceElevated = QColor{QStringLiteral("#303342")};
  tok.surfaceRaised = QColor{QStringLiteral("#393C4D")};
  tok.surfaceHover = QColor{QStringLiteral("#44475A")};
  tok.surfaceInverse = QColor{QStringLiteral("#F8F8F2")};

  tok.textPrimary = QColor{QStringLiteral("#F8F8F2")};
  tok.textSecondary = QColor{QStringLiteral("#E2E2DC")};
  tok.textMuted = QColor{QStringLiteral("#6272A4")};
  tok.textDisabled = QColor{QStringLiteral("#4C567A")};
  tok.textInverse = QColor{QStringLiteral("#282A36")};

  tok.primary = QColor{QStringLiteral("#BD93F9")};
  tok.onPrimary = QColor{QStringLiteral("#1E1F29")};

  tok.borderSubtle = QColor{QStringLiteral("#343746")};
  tok.borderPassive = QColor{QStringLiteral("#6272A4")};
  tok.borderStrong = QColor{QStringLiteral("#8292C4")};
  tok.borderHover = QColor{0x8B, 0xE9, 0xFD, 0x55};
  tok.borderFocus = QColor{QStringLiteral("#8BE9FD")};
  tok.borderActive = QColor{QStringLiteral("#BD93F9")};
  tok.borderUrgent = QColor{QStringLiteral("#FF5555")};

  tok.glowCyanSoft = QColor{0x8B, 0xE9, 0xFD, 0x33};
  tok.glowBlueSoft = QColor{0x62, 0x72, 0xA4, 0x30};
  tok.glowVioletSoft = QColor{0xBD, 0x93, 0xF9, 0x30};
  tok.scrim = QColor{0x00, 0x00, 0x00, 0x88};
  tok.glassTint = QColor{0x28, 0x2A, 0x36, 0xD8};
  tok.hoverOverlay = QColor{0x8B, 0xE9, 0xFD, 0x12};
  tok.pressedOverlay = QColor{0x8B, 0xE9, 0xFD, 0x22};
  tok.disabledOverlay = QColor{0x28, 0x2A, 0x36, 0x80};
  tok.focusRing = QColor{QStringLiteral("#8BE9FD")};
  tok.shadow = QColor{QStringLiteral("#000000")};

  tok.error = QColor{QStringLiteral("#FF5555")};
  tok.warning = QColor{QStringLiteral("#FFB86C")};
  tok.success = QColor{QStringLiteral("#50FA7B")};
  tok.onError = QColor{QStringLiteral("#1E1F29")};

  tok.accentCyan = QColor{QStringLiteral("#8BE9FD")};
  tok.accentBlue = QColor{QStringLiteral("#6272A4")};
  tok.accentViolet = QColor{QStringLiteral("#BD93F9")};
  tok.brandForeground = QColor{QStringLiteral("#E2C2FF")};
  tok.accentYellow = QColor{QStringLiteral("#F1FA8C")};

  tok.workspaceOccupied = QColor{QStringLiteral("#343746")};
  tok.workspaceActive = QColor{QStringLiteral("#44475A")};

  return tok;
}

ColorTokens holoNightAlucardTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#FFFFFF")};
  tok.surface = QColor{QStringLiteral("#FCF8E8")};
  tok.surfaceElevated = QColor{QStringLiteral("#F5F0DC")};
  tok.surfaceRaised = QColor{QStringLiteral("#EDE7CE")};
  tok.surfaceHover = QColor{QStringLiteral("#CFCFDE")};
  tok.surfaceInverse = QColor{QStringLiteral("#1F1F1F")};

  tok.textPrimary = QColor{QStringLiteral("#1F1F1F")};
  tok.textSecondary = QColor{QStringLiteral("#4A4738")};
  tok.textMuted = QColor{QStringLiteral("#6C664B")};
  tok.textDisabled = QColor{QStringLiteral("#9A9275")};
  tok.textInverse = QColor{QStringLiteral("#FFFBEB")};

  tok.primary = QColor{QStringLiteral("#644AC9")};
  tok.onPrimary = QColor{QStringLiteral("#FFFFFF")};

  tok.borderSubtle = QColor{QStringLiteral("#E3DDC7")};
  tok.borderPassive = QColor{QStringLiteral("#A59E82")};
  tok.borderStrong = QColor{QStringLiteral("#6C664B")};
  tok.borderHover = QColor{0x03, 0x6A, 0x96, 0x44};
  tok.borderFocus = QColor{QStringLiteral("#036A96")};
  tok.borderActive = QColor{QStringLiteral("#644AC9")};
  tok.borderUrgent = QColor{QStringLiteral("#CB3A2A")};

  tok.glowCyanSoft = QColor{0x03, 0x6A, 0x96, 0x25};
  tok.glowBlueSoft = QColor{0x34, 0x54, 0xB4, 0x25};
  tok.glowVioletSoft = QColor{0x64, 0x4A, 0xC9, 0x25};
  tok.scrim = QColor{0x00, 0x00, 0x00, 0x4D};
  tok.glassTint = QColor{0xFF, 0xFB, 0xEB, 0xD8};
  tok.hoverOverlay = QColor{0x64, 0x4A, 0xC9, 0x12};
  tok.pressedOverlay = QColor{0x64, 0x4A, 0xC9, 0x22};
  tok.disabledOverlay = QColor{0xFF, 0xFB, 0xEB, 0x99};
  tok.focusRing = QColor{QStringLiteral("#036A96")};
  tok.shadow = QColor{QStringLiteral("#000000")};

  tok.error = QColor{QStringLiteral("#CB3A2A")};
  tok.warning = QColor{QStringLiteral("#A34D14")};
  tok.success = QColor{QStringLiteral("#14710A")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};

  tok.accentCyan = QColor{QStringLiteral("#036A96")};
  tok.accentBlue = QColor{QStringLiteral("#3454B4")};
  tok.accentViolet = QColor{QStringLiteral("#644AC9")};
  tok.brandForeground = QColor{QStringLiteral("#5137B3")};
  tok.accentYellow = QColor{QStringLiteral("#846E15")};

  tok.workspaceOccupied = QColor{QStringLiteral("#F5F0DC")};
  tok.workspaceActive = QColor{QStringLiteral("#CFCFDE")};

  return tok;
}

ColorTokens nordFrostTokens() {
  ColorTokens tok;

  tok.background = QColor{QStringLiteral("#2E3440")};
  tok.surface = QColor{QStringLiteral("#373E4E")};
  tok.surfaceElevated = QColor{QStringLiteral("#40495B")};
  tok.surfaceRaised = QColor{QStringLiteral("#495367")};
  tok.surfaceHover = QColor{QStringLiteral("#566277")};
  tok.surfaceInverse = QColor{QStringLiteral("#ECEFF4")};
  tok.textPrimary = QColor{QStringLiteral("#ECEFF4")};
  tok.textSecondary = QColor{QStringLiteral("#E5E9F0")};
  tok.textMuted = QColor{QStringLiteral("#B8C1D1")};
  tok.textDisabled = QColor{QStringLiteral("#7B879D")};
  tok.textInverse = QColor{QStringLiteral("#2E3440")};
  tok.primary = QColor{QStringLiteral("#88C0D0")};
  tok.onPrimary = QColor{QStringLiteral("#2E3440")};
  tok.borderSubtle = QColor{QStringLiteral("#4C566A")};
  tok.borderPassive = QColor{QStringLiteral("#69778F")};
  tok.borderStrong = QColor{QStringLiteral("#8A99B2")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#8FBCBB"), 0x55);
  tok.borderFocus = QColor{QStringLiteral("#88C0D0")};
  tok.borderActive = QColor{QStringLiteral("#81A1C1")};
  tok.borderUrgent = QColor{QStringLiteral("#E49399")};
  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#8FBCBB"), 0x33);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#81A1C1"), 0x30);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#B48EAD"), 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#000000"), 0x88);
  tok.glassTint = colorWithAlpha(QStringLiteral("#3B4252"), 0xd8);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#88C0D0"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#88C0D0"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#2E3440"), 0x80);
  tok.focusRing = tok.borderFocus;
  tok.shadow = QColor{QStringLiteral("#000000")};
  tok.error = QColor{QStringLiteral("#E49399")};
  tok.warning = QColor{QStringLiteral("#EBCB8B")};
  tok.success = QColor{QStringLiteral("#A3BE8C")};
  tok.onError = QColor{QStringLiteral("#2E3440")};
  tok.accentCyan = QColor{QStringLiteral("#8FBCBB")};
  tok.accentBlue = QColor{QStringLiteral("#81A1C1")};
  tok.accentViolet = QColor{QStringLiteral("#B48EAD")};
  tok.brandForeground = QColor{QStringLiteral("#D8DEE9")};
  tok.accentYellow = QColor{QStringLiteral("#EBCB8B")};
  tok.workspaceOccupied = QColor{QStringLiteral("#3B4252")};
  tok.workspaceActive = QColor{QStringLiteral("#434C5E")};
  tok.ansiBlack = QColor{QStringLiteral("#3B4252")};
  tok.ansiRed = QColor{QStringLiteral("#E49399")};
  tok.ansiGreen = QColor{QStringLiteral("#A3BE8C")};
  tok.ansiYellow = QColor{QStringLiteral("#EBCB8B")};
  tok.ansiBlue = QColor{QStringLiteral("#81A1C1")};
  tok.ansiMagenta = QColor{QStringLiteral("#B48EAD")};
  tok.ansiCyan = QColor{QStringLiteral("#8FBCBB")};
  tok.ansiWhite = QColor{QStringLiteral("#E5E9F0")};
  tok.ansiBrightBlack = QColor{QStringLiteral("#4C566A")};
  tok.ansiBrightRed = QColor{QStringLiteral("#D08770")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#B5D19E")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#F2D9A6")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#9AB8D3")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#C7A6C1")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#A3D1D0")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#ECEFF4")};
  return tok;
}

ColorTokens nordSnowTokens() {
  ColorTokens tok = nordFrostTokens();
  tok.background = QColor{QStringLiteral("#ECEFF4")};
  tok.surface = QColor{QStringLiteral("#E4E8EF")};
  tok.surfaceElevated = QColor{QStringLiteral("#DAE0EB")};
  tok.surfaceRaised = QColor{QStringLiteral("#D1D8E4")};
  tok.surfaceHover = QColor{QStringLiteral("#C8D0DD")};
  tok.surfaceInverse = QColor{QStringLiteral("#2E3440")};
  tok.textPrimary = QColor{QStringLiteral("#2E3440")};
  tok.textSecondary = QColor{QStringLiteral("#3B4252")};
  tok.textMuted = QColor{QStringLiteral("#58657A")};
  tok.textDisabled = QColor{QStringLiteral("#929CAF")};
  tok.textInverse = QColor{QStringLiteral("#ECEFF4")};
  tok.primary = QColor{QStringLiteral("#3F5F85")};
  tok.onPrimary = QColor{QStringLiteral("#FFFFFF")};
  tok.borderSubtle = QColor{QStringLiteral("#C2CAD7")};
  tok.borderPassive = QColor{QStringLiteral("#929CAF")};
  tok.borderStrong = QColor{QStringLiteral("#69778F")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#315E7A"), 0x44);
  tok.borderFocus = QColor{QStringLiteral("#315E7A")};
  tok.borderActive = tok.primary;
  tok.borderUrgent = QColor{QStringLiteral("#9B3C45")};
  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#315E7A"), 0x25);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#3F5F85"), 0x25);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#5B4675"), 0x25);
  tok.scrim = colorWithAlpha(QStringLiteral("#2E3440"), 0x66);
  tok.glassTint = colorWithAlpha(QStringLiteral("#ECEFF4"), 0xd8);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#3F5F85"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#3F5F85"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#ECEFF4"), 0x99);
  tok.focusRing = tok.borderFocus;
  tok.error = QColor{QStringLiteral("#9B3C45")};
  tok.warning = QColor{QStringLiteral("#705A0C")};
  tok.success = QColor{QStringLiteral("#35683A")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};
  tok.accentCyan = QColor{QStringLiteral("#315E7A")};
  tok.accentBlue = QColor{QStringLiteral("#3F5F85")};
  tok.accentViolet = QColor{QStringLiteral("#5B4675")};
  tok.brandForeground = QColor{QStringLiteral("#5B4675")};
  tok.accentYellow = QColor{QStringLiteral("#78620F")};
  tok.workspaceOccupied = QColor{QStringLiteral("#D8DEE9")};
  tok.workspaceActive = QColor{QStringLiteral("#C8D0DD")};
  return tok;
}

ColorTokens everforestCanopyTokens() {
  ColorTokens tok;
  tok.background = QColor{QStringLiteral("#2D353B")};
  tok.surface = QColor{QStringLiteral("#343F44")};
  tok.surfaceElevated = QColor{QStringLiteral("#3D484D")};
  tok.surfaceRaised = QColor{QStringLiteral("#465157")};
  tok.surfaceHover = QColor{QStringLiteral("#4F585E")};
  tok.surfaceInverse = QColor{QStringLiteral("#FDF6E3")};
  tok.textPrimary = QColor{QStringLiteral("#D3C6AA")};
  tok.textSecondary = QColor{QStringLiteral("#D3C6AA")};
  tok.textMuted = QColor{QStringLiteral("#9DA9A0")};
  tok.textDisabled = QColor{QStringLiteral("#7A8478")};
  tok.textInverse = QColor{QStringLiteral("#5C6A72")};
  tok.primary = QColor{QStringLiteral("#A7C080")};
  tok.onPrimary = QColor{QStringLiteral("#2D353B")};
  tok.borderSubtle = QColor{QStringLiteral("#4F585E")};
  tok.borderPassive = QColor{QStringLiteral("#7A8478")};
  tok.borderStrong = QColor{QStringLiteral("#9DA9A0")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#83C092"), 0x55);
  tok.borderFocus = QColor{QStringLiteral("#83C092")};
  tok.borderActive = QColor{QStringLiteral("#A7C080")};
  tok.borderUrgent = QColor{QStringLiteral("#E67E80")};
  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#83C092"), 0x33);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#7FBBB3"), 0x30);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#D699B6"), 0x30);
  tok.scrim = colorWithAlpha(QStringLiteral("#000000"), 0x88);
  tok.glassTint = colorWithAlpha(QStringLiteral("#343F44"), 0xd8);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#83C092"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#83C092"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#2D353B"), 0x80);
  tok.focusRing = tok.borderFocus;
  tok.shadow = QColor{QStringLiteral("#000000")};
  tok.error = QColor{QStringLiteral("#E67E80")};
  tok.warning = QColor{QStringLiteral("#DBBC7F")};
  tok.success = QColor{QStringLiteral("#A7C080")};
  tok.onError = QColor{QStringLiteral("#2D353B")};
  tok.accentCyan = QColor{QStringLiteral("#83C092")};
  tok.accentBlue = QColor{QStringLiteral("#7FBBB3")};
  tok.accentViolet = QColor{QStringLiteral("#D699B6")};
  tok.brandForeground = QColor{QStringLiteral("#D3C6AA")};
  tok.accentYellow = QColor{QStringLiteral("#DBBC7F")};
  tok.workspaceOccupied = QColor{QStringLiteral("#3D484D")};
  tok.workspaceActive = QColor{QStringLiteral("#475258")};
  tok.ansiBlack = QColor{QStringLiteral("#343F44")};
  tok.ansiRed = QColor{QStringLiteral("#E67E80")};
  tok.ansiGreen = QColor{QStringLiteral("#A7C080")};
  tok.ansiYellow = QColor{QStringLiteral("#DBBC7F")};
  tok.ansiBlue = QColor{QStringLiteral("#7FBBB3")};
  tok.ansiMagenta = QColor{QStringLiteral("#D699B6")};
  tok.ansiCyan = QColor{QStringLiteral("#83C092")};
  tok.ansiWhite = QColor{QStringLiteral("#D3C6AA")};
  tok.ansiBrightBlack = QColor{QStringLiteral("#7A8478")};
  tok.ansiBrightRed = QColor{QStringLiteral("#F09A9C")};
  tok.ansiBrightGreen = QColor{QStringLiteral("#B8CE99")};
  tok.ansiBrightYellow = QColor{QStringLiteral("#E4CC9A")};
  tok.ansiBrightBlue = QColor{QStringLiteral("#9CCBC5")};
  tok.ansiBrightMagenta = QColor{QStringLiteral("#E0AFC7")};
  tok.ansiBrightCyan = QColor{QStringLiteral("#9DD0AA")};
  tok.ansiBrightWhite = QColor{QStringLiteral("#FDF6E3")};
  return tok;
}

ColorTokens everforestGladeTokens() {
  ColorTokens tok = everforestCanopyTokens();
  tok.background = QColor{QStringLiteral("#FDF6E3")};
  tok.surface = QColor{QStringLiteral("#F3EFD8")};
  tok.surfaceElevated = QColor{QStringLiteral("#E9E5CF")};
  tok.surfaceRaised = QColor{QStringLiteral("#E0DCC7")};
  tok.surfaceHover = QColor{QStringLiteral("#D8D4BF")};
  tok.surfaceInverse = QColor{QStringLiteral("#2D353B")};
  tok.textPrimary = QColor{QStringLiteral("#4F5B63")};
  tok.textSecondary = QColor{QStringLiteral("#4F5B63")};
  tok.textMuted = QColor{QStringLiteral("#6F7B73")};
  tok.textDisabled = QColor{QStringLiteral("#A6B0A0")};
  tok.textInverse = QColor{QStringLiteral("#D3C6AA")};
  tok.primary = QColor{QStringLiteral("#35683A")};
  tok.onPrimary = QColor{QStringLiteral("#FFFFFF")};
  tok.borderSubtle = QColor{QStringLiteral("#D6D3BE")};
  tok.borderPassive = QColor{QStringLiteral("#A6B0A0")};
  tok.borderStrong = QColor{QStringLiteral("#76847B")};
  tok.borderHover = colorWithAlpha(QStringLiteral("#2F6F61"), 0x44);
  tok.borderFocus = QColor{QStringLiteral("#2F6F61")};
  tok.borderActive = tok.primary;
  tok.borderUrgent = QColor{QStringLiteral("#9B3C45")};
  tok.glowCyanSoft = colorWithAlpha(QStringLiteral("#2F6F61"), 0x25);
  tok.glowBlueSoft = colorWithAlpha(QStringLiteral("#315E7A"), 0x25);
  tok.glowVioletSoft = colorWithAlpha(QStringLiteral("#6A4570"), 0x25);
  tok.scrim = colorWithAlpha(QStringLiteral("#5C6A72"), 0x66);
  tok.glassTint = colorWithAlpha(QStringLiteral("#FDF6E3"), 0xd8);
  tok.hoverOverlay = colorWithAlpha(QStringLiteral("#35683A"), 0x12);
  tok.pressedOverlay = colorWithAlpha(QStringLiteral("#35683A"), 0x22);
  tok.disabledOverlay = colorWithAlpha(QStringLiteral("#FDF6E3"), 0x99);
  tok.focusRing = tok.borderFocus;
  tok.error = QColor{QStringLiteral("#9B3C45")};
  tok.warning = QColor{QStringLiteral("#8A4D18")};
  tok.success = QColor{QStringLiteral("#35683A")};
  tok.onError = QColor{QStringLiteral("#FFFFFF")};
  tok.accentCyan = QColor{QStringLiteral("#2F6F61")};
  tok.accentBlue = QColor{QStringLiteral("#315E7A")};
  tok.accentViolet = QColor{QStringLiteral("#6A4570")};
  tok.brandForeground = QColor{QStringLiteral("#35683A")};
  tok.accentYellow = QColor{QStringLiteral("#8A4D18")};
  tok.workspaceOccupied = QColor{QStringLiteral("#EFEBD4")};
  tok.workspaceActive = QColor{QStringLiteral("#E0DCC7")};
  return tok;
}

}  // namespace

QColor detail::interactionFill(const QColor& base, const QColor& text, bool pressed) {
  const double delta = pressed ? -0.05 : 0.025;
  const double foreground = luminance(text);
  auto preferred = shifted(base, delta);
  if (preferred.isValid() && contrast(foreground, luminance(preferred)) >= kTextContrast) {
    return preferred;
  }
  auto reverse = shifted(base, -delta);
  if (reverse.isValid() && contrast(foreground, luminance(reverse)) >= kTextContrast) {
    return reverse;
  }
  // Custom palettes can already have insufficient contrast.
  return preferred.isValid() ? preferred : reverse;
}

QColor detail::selectionForeground(const ColorTokens& tokens) {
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

void detail::finalizeAccent(ColorTokens& tok) {
  const double base = luminance(tok.primary);
  if (contrast(luminance(tok.onPrimary), base) < kTextContrast) {
    tok.onPrimary = contrast(0, base) > contrast(1, base) ? Qt::black : Qt::white;
  }
  tok.primaryHover = interactionFill(tok.primary, tok.onPrimary, false);
  tok.primaryPressed = interactionFill(tok.primary, tok.onPrimary, true);
  tok.textAccent = tok.primary;
  tok.surfaceSelected = tok.primary;
  tok.surfaceSelected.setAlphaF(0.14);
  tok.surfaceSelectedHover = tok.primary;
  tok.surfaceSelectedHover.setAlphaF(0.20);
  tok.selectionIndicator = tok.primary;
}

ColorTokens tokensForScheme(ThemeSchemeKind scheme) {
  auto tok = detail::schemeDefaults(scheme);
  detail::finalizeAccent(tok);
  return tok;
}

ColorTokens detail::schemeDefaults(ThemeSchemeKind scheme) {
  switch (scheme) {
    case ThemeSchemeKind::HoloNightDark:
      return holoNightDarkTokens();
    case ThemeSchemeKind::HoloNightLight:
      return holoNightLightTokens();
    case ThemeSchemeKind::HoloNightMocha:
      return catppuccinMochaTokens();
    case ThemeSchemeKind::HoloNightLatte:
      return catppuccinLatteTokens();
    case ThemeSchemeKind::HoloNightStorm:
      return tokyoNightStormTokens();
    case ThemeSchemeKind::HoloNightDay:
      return tokyoNightDayTokens();
    case ThemeSchemeKind::HoloNightEmber:
      return gruvboxEmberTokens();
    case ThemeSchemeKind::HoloNightSol:
      return gruvboxSolTokens();
    case ThemeSchemeKind::HoloNightCyberD:
      return holoNightCyberDTokens();
    case ThemeSchemeKind::HoloNightCyberL:
      return holoNightCyberLTokens();
    case ThemeSchemeKind::HoloNightDracula:
      return holoNightDraculaTokens();
    case ThemeSchemeKind::HoloNightAlucard:
      return holoNightAlucardTokens();
    case ThemeSchemeKind::HoloNightFrost:
      return nordFrostTokens();
    case ThemeSchemeKind::HoloNightSnow:
      return nordSnowTokens();
    case ThemeSchemeKind::HoloNightCanopy:
      return everforestCanopyTokens();
    case ThemeSchemeKind::HoloNightGlade:
      return everforestGladeTokens();
  }
  return holoNightDarkTokens();
}

QPalette buildPalette(const ColorTokens& tok) {
  // Derive disabled colors by blending 50% toward surface
  auto dim = [&](const QColor& col) -> QColor {
    return QColor::fromRgbF(static_cast<float>((col.redF() * 0.5) + (tok.background.redF() * 0.5)),
                            static_cast<float>((col.greenF() * 0.5) + (tok.background.greenF() * 0.5)),
                            static_cast<float>((col.blueF() * 0.5) + (tok.background.blueF() * 0.5)), col.alphaF());
  };

  QPalette pal;

  // Active group
  pal.setColor(QPalette::Active, QPalette::Window, tok.background);
  pal.setColor(QPalette::Active, QPalette::WindowText, tok.textPrimary);
  pal.setColor(QPalette::Active, QPalette::Base, tok.surface);
  pal.setColor(QPalette::Active, QPalette::AlternateBase, tok.surfaceElevated);
  pal.setColor(QPalette::Active, QPalette::Text, tok.textPrimary);
  pal.setColor(QPalette::Active, QPalette::Button, tok.surfaceRaised);
  pal.setColor(QPalette::Active, QPalette::ButtonText, tok.textPrimary);
  pal.setColor(QPalette::Active, QPalette::Highlight, tok.primary);
  pal.setColor(QPalette::Active, QPalette::HighlightedText, tok.onPrimary);
  pal.setColor(QPalette::Active, QPalette::Link, tok.primary);
  pal.setColor(QPalette::Active, QPalette::LinkVisited, tok.error);
  pal.setColor(QPalette::Active, QPalette::Mid, tok.borderPassive);
  pal.setColor(QPalette::Active, QPalette::Dark, tok.borderPassive);
  pal.setColor(QPalette::Active, QPalette::Light, tok.surfaceRaised);
  pal.setColor(QPalette::Active, QPalette::Midlight, tok.surfaceRaised);
  pal.setColor(QPalette::Active, QPalette::Shadow, tok.borderPassive);
  pal.setColor(QPalette::Active, QPalette::BrightText, tok.textPrimary);
  pal.setColor(QPalette::Active, QPalette::ToolTipBase, tok.surfaceInverse);
  pal.setColor(QPalette::Active, QPalette::ToolTipText, tok.textInverse);
  pal.setColor(QPalette::Active, QPalette::PlaceholderText, tok.textMuted);

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  pal.setColor(QPalette::Active, QPalette::Accent, tok.primary);
#endif

  // Inactive group — identical to Active for tiling WM use
  for (int role = 0; role < static_cast<int>(QPalette::NColorRoles); ++role) {
    const auto colorRole = static_cast<QPalette::ColorRole>(role);
    pal.setColor(QPalette::Inactive, colorRole, pal.color(QPalette::Active, colorRole));
  }

  // Disabled group — text/accent roles dimmed, fill roles unchanged
  pal.setColor(QPalette::Disabled, QPalette::Window, tok.background);
  pal.setColor(QPalette::Disabled, QPalette::Base, tok.surface);
  pal.setColor(QPalette::Disabled, QPalette::AlternateBase, tok.surfaceElevated);
  pal.setColor(QPalette::Disabled, QPalette::Button, tok.surfaceRaised);
  pal.setColor(QPalette::Disabled, QPalette::ToolTipBase, tok.surfaceInverse);
  pal.setColor(QPalette::Disabled, QPalette::Mid, tok.borderPassive);
  pal.setColor(QPalette::Disabled, QPalette::Dark, tok.borderPassive);
  pal.setColor(QPalette::Disabled, QPalette::Light, tok.surfaceRaised);
  pal.setColor(QPalette::Disabled, QPalette::Midlight, tok.surfaceRaised);
  pal.setColor(QPalette::Disabled, QPalette::Shadow, tok.borderPassive);
  pal.setColor(QPalette::Disabled, QPalette::WindowText, tok.textDisabled);
  pal.setColor(QPalette::Disabled, QPalette::Text, tok.textDisabled);
  pal.setColor(QPalette::Disabled, QPalette::ButtonText, tok.textDisabled);
  pal.setColor(QPalette::Disabled, QPalette::BrightText, tok.textDisabled);
  pal.setColor(QPalette::Disabled, QPalette::ToolTipText, tok.textDisabled);
  pal.setColor(QPalette::Disabled, QPalette::PlaceholderText, tok.textDisabled);
  pal.setColor(QPalette::Disabled, QPalette::Highlight, dim(tok.primary));
  pal.setColor(QPalette::Disabled, QPalette::HighlightedText, dim(tok.onPrimary));
  pal.setColor(QPalette::Disabled, QPalette::Link, dim(tok.primary));
  pal.setColor(QPalette::Disabled, QPalette::LinkVisited, dim(tok.error));

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  pal.setColor(QPalette::Disabled, QPalette::Accent, dim(tok.primary));
#endif
  return pal;
}

}  // namespace Holonight
