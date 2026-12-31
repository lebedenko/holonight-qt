// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonight/appearance.h"
#include "holonight/palette.h"
#include "holonight/theme_catalog.h"
#include "palette_contrast.h"
#include "palette_p.h"
#include "themeresolver.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <array>
#include <gtest/gtest.h>

// Guard: if ColorTokens shrinks unexpectedly, operator== silently covers fewer fields.
// Update kExpectedMinSize when intentionally removing fields.
static_assert(sizeof(Holonight::ColorTokens) > 1000,
              "ColorTokens is smaller than expected — verify operator== still covers all fields");

namespace {

class EnvGuard {
 public:
  explicit EnvGuard(const char* name) : name_{name}, had_value_{qEnvironmentVariableIsSet(name)} {
    if (had_value_) {
      old_value_ = qgetenv(name);
    }
  }
  EnvGuard(const EnvGuard&) = delete;
  EnvGuard& operator=(const EnvGuard&) = delete;
  EnvGuard(EnvGuard&&) = delete;
  EnvGuard& operator=(EnvGuard&&) = delete;

  ~EnvGuard() {
    if (had_value_) {
      qputenv(name_, old_value_);
    } else {
      qunsetenv(name_);
    }
  }

 private:
  const char* name_;
  bool had_value_;
  QByteArray old_value_;
};

Holonight::ResolvedAppearance makeConfig(Holonight::ColorMode mode, const QString& accent = {},
                                         const QString& scheme = {}) {
  Holonight::ResolvedAppearance cfg;
  cfg.accent = accent;
  if (scheme.isEmpty()) {
    cfg.theme_scheme = mode == Holonight::ColorMode::Light ? Holonight::ThemeSchemeKind::HoloNightLight
                                                           : Holonight::ThemeSchemeKind::HoloNightDark;
  } else {
    cfg.theme_scheme = Holonight::themeVariantForSchemeId(scheme)->scheme;
  }
  return cfg;
}

void expectInteraction(const QColor& base, const QColor& fill, double points) {
  const auto from = oklab(base);
  const auto target = oklab(fill);
  EXPECT_NEAR(std::abs(target.lightness - from.lightness), points, 0.3);
  // Angular difference, allowing for 8-bit rounding in low-chroma colors.
  const double angle = std::atan2((from.a * target.b) - (from.b * target.a), (from.a * target.a) + (from.b * target.b));
  EXPECT_LT(std::abs(angle), 0.08);
}

void expectDerivedAccent(const Holonight::ColorTokens& tok, const QColor& primary) {
  EXPECT_EQ(tok.primary, primary);
  EXPECT_EQ(tok.textAccent, tok.primary);
  EXPECT_EQ(tok.borderActive, primary);
  QColor expected = primary;
  expected.setAlpha(0x22);
  EXPECT_EQ(tok.glowCyanSoft, expected);
  expected.setAlpha(0x18);
  EXPECT_EQ(tok.glowBlueSoft, expected);
  expected.setAlpha(0x12);
  EXPECT_EQ(tok.glowVioletSoft, expected);
}

}  // namespace

// ── Mode resolution ───────────────────────────────────────────────────────────

TEST(ThemeResolver, EmptyAccentKeepsNativeSchemePrimary) {
  const Holonight::ColorTokens tok = Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark));
  const Holonight::ColorTokens base = Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDark);
  EXPECT_EQ(tok.background, base.background);
  EXPECT_EQ(tok.primary, base.primary);
  EXPECT_EQ(tok.primaryHover, base.primaryHover);
  EXPECT_EQ(tok.primaryPressed, base.primaryPressed);
}

TEST(ThemeResolver, InvalidAccentKeepsNativeSchemePrimary) {
  const Holonight::ColorTokens tok =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("magenta")));
  const Holonight::ColorTokens base = Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDark);
  EXPECT_EQ(tok.background, base.background);
  EXPECT_EQ(tok.primary, base.primary);
}

TEST(ThemeResolver, DefaultAccentKeepsNativeSchemePrimary) {
  const Holonight::ColorTokens tok = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("default"), QStringLiteral("holonight-mocha")));
  const Holonight::ColorTokens base = Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightMocha);
  EXPECT_EQ(tok.primary, base.primary);
  EXPECT_EQ(tok.primaryHover, base.primaryHover);
  EXPECT_EQ(tok.primaryPressed, base.primaryPressed);
}

TEST(ThemeResolver, AccentCyanOverridesCorrectSlots) {
  const Holonight::ColorTokens tok =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan")));

  expectDerivedAccent(tok, QColor{QStringLiteral("#56D7FF")});

  // Non-accent slots must stay at base dark values.
  const Holonight::ColorTokens base = Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDark);
  EXPECT_EQ(tok.background, base.background);
  EXPECT_EQ(tok.accentCyan, base.accentCyan);
  EXPECT_EQ(tok.accentBlue, base.accentBlue);
}

TEST(ThemeResolver, AccentBlueOverridesCorrectSlots) {
  const Holonight::ColorTokens tok =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("blue")));

  expectDerivedAccent(tok, QColor{QStringLiteral("#3A81F2")});
}

TEST(ThemeResolver, AccentVioletOverridesCorrectSlots) {
  const Holonight::ColorTokens tok =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("violet")));

  expectDerivedAccent(tok, QColor{QStringLiteral("#8A73FF")});
}

TEST(ThemeResolver, AccentYellowOverridesCorrectSlots) {
  const Holonight::ColorTokens tok =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("yellow")));

  expectDerivedAccent(tok, QColor{QStringLiteral("#F8B83B")});
}

TEST(ThemeResolver, CatppuccinAccentCyanUsesSchemeNativeColors) {
  const Holonight::ColorTokens mocha = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-mocha")));
  EXPECT_EQ(mocha.primary, QColor(QStringLiteral("#89DCEB")));
  EXPECT_EQ(mocha.borderActive, QColor(QStringLiteral("#89DCEB")));

  const Holonight::ColorTokens latte = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-latte")));
  EXPECT_EQ(latte.primary, QColor(QStringLiteral("#04A5E5")));
  EXPECT_EQ(latte.borderActive, QColor(QStringLiteral("#04A5E5")));
}

TEST(ThemeResolver, CatppuccinAccentOverridesKeepSchemeBases) {
  const Holonight::ColorTokens mochaViolet = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("violet"), QStringLiteral("holonight-mocha")));
  EXPECT_EQ(mochaViolet.primary, QColor(QStringLiteral("#CBA6F7")));

  const Holonight::ColorTokens latteYellow = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("yellow"), QStringLiteral("holonight-latte")));
  EXPECT_EQ(latteYellow.primary, QColor(QStringLiteral("#DF8E1D")));
}

TEST(ThemeResolver, SchemesResolveToConcreteCatalogEntries) {
  const Holonight::ColorTokens holonightDark = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-dark")));
  const Holonight::ColorTokens holonightStorm = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-storm")));
  const Holonight::ColorTokens holonightLight = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-light")));
  const Holonight::ColorTokens holonightMocha = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-mocha")));
  const Holonight::ColorTokens holonightLatte = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-latte")));
  const Holonight::ColorTokens holonightDay = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-day")));
  const Holonight::ColorTokens holonightEmber = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-ember")));
  const Holonight::ColorTokens holonightSol = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-sol")));
  const Holonight::ColorTokens holonightCyberD = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-cyber-d")));
  const Holonight::ColorTokens holonightCyberL = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-cyber-l")));

  EXPECT_EQ(holonightDark.background, Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDark).background);
  EXPECT_EQ(holonightStorm.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightStorm).background);
  EXPECT_EQ(holonightLight.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightLight).background);
  EXPECT_EQ(holonightMocha.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightMocha).background);
  EXPECT_EQ(holonightLatte.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightLatte).background);
  EXPECT_EQ(holonightDay.background, Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDay).background);
  EXPECT_EQ(holonightEmber.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightEmber).background);
  EXPECT_EQ(holonightSol.background, Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightSol).background);
  EXPECT_EQ(holonightCyberD.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightCyberD).background);
  EXPECT_EQ(holonightCyberL.background,
            Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightCyberL).background);
  EXPECT_NE(holonightDark.background, holonightStorm.background);
  EXPECT_NE(holonightDark.background, holonightMocha.background);
  EXPECT_NE(holonightStorm.background, holonightMocha.background);
  EXPECT_NE(holonightLight.background, holonightDay.background);
  EXPECT_NE(holonightLight.background, holonightLatte.background);
  EXPECT_NE(holonightDay.background, holonightLatte.background);
  EXPECT_NE(holonightDark.background, holonightCyberD.background);
  EXPECT_NE(holonightLight.background, holonightCyberL.background);
}

TEST(ThemeResolver, EveryCatalogSchemeResolvesToItsBaseTokens) {
  for (const Holonight::ThemeVariantCatalogEntry& variant : Holonight::themeVariants()) {
    const Holonight::ColorTokens resolved = Holonight::ThemeResolver::resolve(
        makeConfig(Holonight::ColorMode::Dark, QStringLiteral("default"), variant.id));
    EXPECT_EQ(resolved, Holonight::tokensForScheme(variant.scheme)) << variant.id.toStdString();
  }
}

TEST(ThemeResolver, EveryCatalogAccentPreservesFocusAndReadableSelection) {
  ASSERT_EQ(Holonight::themeVariants().size(), 16);
  for (const auto& variant : Holonight::themeVariants()) {
    const auto base = Holonight::tokensForScheme(variant.scheme);
    for (const bool pressed : {false, true}) {
      const auto fill = Holonight::detail::interactionFill(base.surfaceRaised, base.textPrimary, pressed);
      EXPECT_GE(contrastRatio(base.textPrimary, fill), 4.5) << variant.id.toStdString();
      EXPECT_NEAR(std::abs(oklab(fill).lightness - oklab(base.surfaceRaised).lightness), pressed ? 5 : 2.5, 0.3);
    }
    auto accents = Holonight::accentOptionsForScheme(variant.id);
    accents.append({.id = Holonight::defaultAccentId(), .name = {}, .color = base.primary});
    ASSERT_EQ(accents.size(), 5);
    for (const auto& accent : accents) {
      SCOPED_TRACE((variant.id + '/' + accent.id).toStdString());
      const auto tok = Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, accent.id, variant.id));
      EXPECT_EQ(tok.primary, accent.color);
      EXPECT_EQ(tok.borderActive, accent.id == Holonight::defaultAccentId() ? base.borderActive : tok.primary);
      EXPECT_EQ(tok.borderHover, base.borderHover);
      EXPECT_EQ(tok.hoverOverlay, base.hoverOverlay);
      EXPECT_EQ(tok.pressedOverlay, base.pressedOverlay);
      EXPECT_EQ(tok.disabledOverlay, base.disabledOverlay);
      if (accent.id == Holonight::defaultAccentId()) {
        EXPECT_EQ(tok.glowCyanSoft, base.glowCyanSoft);
        EXPECT_EQ(tok.glowBlueSoft, base.glowBlueSoft);
        EXPECT_EQ(tok.glowVioletSoft, base.glowVioletSoft);
      } else {
        expectDerivedAccent(tok, accent.color);
      }
      EXPECT_EQ(tok.borderFocus, base.borderFocus);
      EXPECT_EQ(tok.focusRing, base.focusRing);
      EXPECT_EQ(tok.background, base.background);
      EXPECT_EQ(tok.surface, base.surface);
      EXPECT_EQ(tok.surfaceElevated, base.surfaceElevated);
      EXPECT_EQ(tok.surfaceRaised, base.surfaceRaised);
      EXPECT_EQ(tok.textAccent, tok.primary);
      EXPECT_EQ(tok.selectionIndicator, tok.primary);
      QColor tint = tok.primary;
      tint.setAlphaF(0.14);
      EXPECT_EQ(tok.surfaceSelected, tint);
      tint.setAlphaF(0.20);
      EXPECT_EQ(tok.surfaceSelectedHover, tint);
      const auto foreground = Holonight::detail::selectionForeground(tok);
      for (const auto& surface : {tok.background, tok.surface, tok.surfaceElevated, tok.surfaceRaised}) {
        for (double alpha : {0.14, 0.20, 0.24}) {
          const auto blend = [alpha](int base, int accent) { return qRound((1 - alpha) * base + alpha * accent); };
          const QColor fill{blend(surface.red(), tok.primary.red()), blend(surface.green(), tok.primary.green()),
                            blend(surface.blue(), tok.primary.blue())};
          EXPECT_GE(contrastRatio(foreground, fill), 4.5) << fill.name().toStdString();
        }
      }
      expectInteraction(tok.primary, tok.primaryHover, 2.5);
      expectInteraction(tok.primary, tok.primaryPressed, 5);
      EXPECT_NE(tok.primary.rgb(), tok.primaryHover.rgb());
      EXPECT_NE(tok.primary.rgb(), tok.primaryPressed.rgb());
      EXPECT_NE(tok.primaryHover.rgb(), tok.primaryPressed.rgb());
      for (const auto& fill : {tok.primary, tok.primaryHover, tok.primaryPressed}) {
        EXPECT_GE(contrastRatio(tok.onPrimary, QColor::fromRgb(fill.rgb())), 4.5) << fill.name().toStdString();
      }
    }
  }
}

TEST(ThemeCatalog, NordAndEverforestVariantsExposeCompleteMetadata) {
  EXPECT_EQ(Holonight::themeFamilies().size(), 8);
  EXPECT_EQ(Holonight::themeVariants().size(), 16);

  struct Expected {
    QString id;
    QString family;
    QString kde_name;
    Holonight::ColorMode mode;
  };
  const std::array<Expected, 4> expected{
      {
          {
              .id = QStringLiteral("holonight-frost"),
              .family = QStringLiteral("nord"),
              .kde_name = QStringLiteral("HoloNight Frost"),
              .mode = Holonight::ColorMode::Dark,
          },
          {
              .id = QStringLiteral("holonight-snow"),
              .family = QStringLiteral("nord"),
              .kde_name = QStringLiteral("HoloNight Snow"),
              .mode = Holonight::ColorMode::Light,
          },
          {
              .id = QStringLiteral("holonight-canopy"),
              .family = QStringLiteral("everforest"),
              .kde_name = QStringLiteral("HoloNight Canopy"),
              .mode = Holonight::ColorMode::Dark,
          },
          {
              .id = QStringLiteral("holonight-glade"),
              .family = QStringLiteral("everforest"),
              .kde_name = QStringLiteral("HoloNight Glade"),
              .mode = Holonight::ColorMode::Light,
          },
      },
  };
  for (const Expected& item : expected) {
    const auto* variant =
        Holonight::themeVariantForSchemeId(QStringLiteral("  ") + item.id.toUpper() + QStringLiteral("  "));
    ASSERT_NE(variant, nullptr);
    EXPECT_EQ(variant->family_id, item.family);
    EXPECT_EQ(variant->mode, item.mode);
    EXPECT_EQ(Holonight::schemeIdForKdeColorSchemeName(item.kde_name), item.id);
    EXPECT_EQ(Holonight::schemeIdForKind(variant->scheme), item.id);
  }
}

TEST(ThemeResolver, DraculaFamilyAccentsUseSchemeNativeColors) {
  const Holonight::ColorTokens dracula = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-dracula")));
  EXPECT_EQ(dracula.primary, QColor(QStringLiteral("#8BE9FD")));

  const Holonight::ColorTokens dracula_blue = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("blue"), QStringLiteral("holonight-dracula")));
  EXPECT_EQ(dracula_blue.primary, QColor(QStringLiteral("#6272A4")));

  const Holonight::ColorTokens alucard = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-alucard")));
  EXPECT_EQ(alucard.primary, QColor(QStringLiteral("#036A96")));
}

TEST(ThemeResolver, CyberAccentCyanUsesSchemeNativeColors) {
  const Holonight::ColorTokens cyberD = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-cyber-d")));
  EXPECT_EQ(cyberD.primary, QColor(QStringLiteral("#39D5FF")));

  const Holonight::ColorTokens cyberL = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-cyber-l")));
  EXPECT_EQ(cyberL.primary, QColor(QStringLiteral("#0E9BD6")));
}

TEST(ThemeResolver, GruvboxAccentCyanUsesSchemeNativeColors) {
  const Holonight::ColorTokens ember = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan"), QStringLiteral("holonight-ember")));
  EXPECT_EQ(ember.primary, QColor(QStringLiteral("#8ec07c")));

  const Holonight::ColorTokens sol = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-sol")));
  EXPECT_EQ(sol.primary, QColor(QStringLiteral("#427b58")));
}

TEST(ThemeResolver, ValidSchemeWinsWhenModeDisagrees) {
  const Holonight::ColorTokens tok = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-day")));
  EXPECT_EQ(tok.background, Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDay).background);
}

TEST(ThemeResolver, BuiltInDarkAndLightSchemesProduceDistinctTokens) {
  const Holonight::ColorTokens dark = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-dark")));
  const Holonight::ColorTokens light = Holonight::ThemeResolver::resolve(
      makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan"), QStringLiteral("holonight-light")));
  EXPECT_NE(dark, light);
}

// ── reload() suppression (tested at resolver level) ──────────────────────────

TEST(ThemeResolver, SameConfigProducesEqualTokens) {
  const Holonight::ResolvedAppearance cfg = makeConfig(Holonight::ColorMode::Dark);
  EXPECT_EQ(Holonight::ThemeResolver::resolve(cfg), Holonight::ThemeResolver::resolve(cfg));
}

TEST(ThemeResolver, DifferentModeProducesUnequalTokens) {
  const Holonight::ColorTokens dark =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan")));
  const Holonight::ColorTokens light =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Light, QStringLiteral("cyan")));
  EXPECT_FALSE(dark == light);
}

TEST(ThemeResolver, DifferentAccentProducesUnequalTokens) {
  const Holonight::ColorTokens cyan =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("cyan")));
  const Holonight::ColorTokens blue =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("blue")));
  EXPECT_FALSE(cyan == blue);
}

TEST(ThemeResolver, SameAccentProducesEqualTokens) {
  const Holonight::ColorTokens tok1 =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("violet")));
  const Holonight::ColorTokens tok2 =
      Holonight::ThemeResolver::resolve(makeConfig(Holonight::ColorMode::Dark, QStringLiteral("violet")));
  EXPECT_EQ(tok1, tok2);
}
