// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "themeresolver.h"

#include "holonight/theme_catalog.h"
#include "palette_p.h"

namespace Holonight {

ColorTokens ThemeResolver::resolveBase(ThemeSchemeKind scheme) { return detail::schemeDefaults(scheme); }

namespace {

bool catppuccinAccent(const QString& accent, ThemeSchemeKind scheme, QColor* out) {
  if (scheme == ThemeSchemeKind::HoloNightMocha) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#89DCEB")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#89B4FA")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#CBA6F7")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#F9E2AF")};
      return true;
    }
  }

  if (scheme == ThemeSchemeKind::HoloNightLatte) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#04A5E5")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#1E66F5")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#8839EF")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#DF8E1D")};
      return true;
    }
  }

  return false;
}

bool gruvboxAccent(const QString& accent, ThemeSchemeKind scheme, QColor* out) {
  if (scheme == ThemeSchemeKind::HoloNightEmber) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#8ec07c")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#83a598")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#d3869b")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#fabd2f")};
      return true;
    }
  }

  if (scheme == ThemeSchemeKind::HoloNightSol) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#427b58")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#076678")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#8f3f71")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#b57614")};
      return true;
    }
  }

  return false;
}

bool cyberAccent(const QString& accent, ThemeSchemeKind scheme, QColor* out) {
  if (scheme == ThemeSchemeKind::HoloNightCyberD) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#39D5FF")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#6B4FE8")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#B26CFF")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#F4C56B")};
      return true;
    }
  }
  if (scheme == ThemeSchemeKind::HoloNightCyberL) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#0E9BD6")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#5538D6")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#8B3FE0")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#B8862A")};
      return true;
    }
  }
  return false;
}

bool draculaAccent(const QString& accent, ThemeSchemeKind scheme, QColor* out) {
  if (scheme == ThemeSchemeKind::HoloNightDracula) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#8BE9FD")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#6272A4")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#BD93F9")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#F1FA8C")};
      return true;
    }
  }

  if (scheme == ThemeSchemeKind::HoloNightAlucard) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#036A96")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#3454B4")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#644AC9")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#846E15")};
      return true;
    }
  }

  return false;
}

bool nordAccent(const QString& accent, ThemeSchemeKind scheme, QColor* out) {
  if (scheme == ThemeSchemeKind::HoloNightFrost) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#8FBCBB")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#81A1C1")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#B48EAD")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#EBCB8B")};
      return true;
    }
  }
  if (scheme == ThemeSchemeKind::HoloNightSnow) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#315E7A")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#3F5F85")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#5B4675")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#78620F")};
      return true;
    }
  }
  return false;
}

bool everforestAccent(const QString& accent, ThemeSchemeKind scheme, QColor* out) {
  if (scheme == ThemeSchemeKind::HoloNightCanopy) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#83C092")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#7FBBB3")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#D699B6")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#DBBC7F")};
      return true;
    }
  }
  if (scheme == ThemeSchemeKind::HoloNightGlade) {
    if (accent == QStringLiteral("cyan")) {
      *out = QColor{QStringLiteral("#2F6F61")};
      return true;
    }
    if (accent == QStringLiteral("blue")) {
      *out = QColor{QStringLiteral("#315E7A")};
      return true;
    }
    if (accent == QStringLiteral("violet")) {
      *out = QColor{QStringLiteral("#6A4570")};
      return true;
    }
    if (accent == QStringLiteral("yellow")) {
      *out = QColor{QStringLiteral("#8A4D18")};
      return true;
    }
  }
  return false;
}

bool tokenAccent(const QString& accent, const ColorTokens& tok, QColor* out) {
  QColor primary;
  if (accent == QStringLiteral("cyan")) {
    primary = tok.accentCyan;
  } else if (accent == QStringLiteral("blue")) {
    primary = tok.accentBlue;
  } else if (accent == QStringLiteral("violet")) {
    primary = tok.accentViolet;
  } else if (accent == QStringLiteral("yellow")) {
    primary = tok.accentYellow;
  } else {
    return false;
  }
  *out = primary;
  return true;
}

void applyAccentOverride(ColorTokens& tok, const QColor& primary) {
  tok.primary = primary;
  tok.borderActive = primary;
  tok.glowCyanSoft = primary;
  tok.glowCyanSoft.setAlpha(0x22);
  tok.glowBlueSoft = primary;
  tok.glowBlueSoft.setAlpha(0x18);
  tok.glowVioletSoft = primary;
  tok.glowVioletSoft.setAlpha(0x12);
}

}  // namespace

void ThemeResolver::applyAccent(ColorTokens& tok, const QString& accent, ThemeSchemeKind scheme) {
  if (accent == defaultAccentId()) {
    return;
  }

  QColor overrideColors;
  if (catppuccinAccent(accent, scheme, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
    return;
  }
  if (gruvboxAccent(accent, scheme, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
    return;
  }
  if (cyberAccent(accent, scheme, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
    return;
  }
  if (draculaAccent(accent, scheme, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
    return;
  }
  if (nordAccent(accent, scheme, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
    return;
  }
  if (everforestAccent(accent, scheme, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
    return;
  }

  if (tokenAccent(accent, tok, &overrideColors)) {
    applyAccentOverride(tok, overrideColors);
  }
}

ColorTokens ThemeResolver::resolve(const ResolvedAppearance& appearance) {
  ColorTokens tok = resolveBase(appearance.theme_scheme);
  applyAccent(tok, appearance.accent, appearance.theme_scheme);
  detail::finalizeAccent(tok);
  return tok;
}

}  // namespace Holonight
