// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "controlpalette.h"

#include "appearancecontext.h"
#include "holonight/appearance_reader.h"
#include "palette_p.h"
#include "themeresolver.h"

#include <QGuiApplication>
#include <QQmlEngine>

#include <algorithm>
#include <array>

namespace {
QColor blend(const QColor& from, const QColor& target, qreal amount) {
  return QColor::fromRgbF(static_cast<float>((from.redF() * (1 - amount)) + (target.redF() * amount)),
                          static_cast<float>((from.greenF() * (1 - amount)) + (target.greenF() * amount)),
                          static_cast<float>((from.blueF() * (1 - amount)) + (target.blueF() * amount)),
                          static_cast<float>((from.alphaF() * (1 - amount)) + (target.alphaF() * amount)));
}
}  // namespace
void ControlPalette::setPalette(QQuickPalette* palette) {
  if (source_ == palette) {
    return;
  }
  if (source_) {
    disconnect(source_, nullptr, this, nullptr);
  }
  source_ = palette;
  if (source_) {
    connect(source_, &QQuickPalette::changed, this, &ControlPalette::refreshPalette);
  }
  refreshPalette();
}
void ControlPalette::setInheritFrom(QQuickPalette* palette) {
  if (inherit_from_ == palette) {
    return;
  }
  if (inherit_from_) {
    disconnect(inherit_from_, nullptr, this, nullptr);
  }
  inherit_from_ = palette;
  if (inherit_from_) {
    connect(inherit_from_, &QQuickPalette::changed, this, &ControlPalette::refreshPalette);
  }
  refreshPalette();
}
void ControlPalette::setColorGroup(int value) {
  if (group_ == value) {
    return;
  }
  group_ = value;
  invalidateColors();
}

void ControlPalette::setTextRole(int value) {
  if (text_role_ == value) {
    return;
  }
  text_role_ = value;
  invalidateColors();
}

void ControlPalette::setFillRole(int value) {
  if (fill_role_ == value) {
    return;
  }
  fill_role_ = value;
  invalidateColors();
}

void ControlPalette::setAppearanceDefaults(bool value) {
  if (appearance_defaults_ == value) {
    return;
  }
  appearance_defaults_ = value;
  invalidateColors();
}

void ControlPalette::invalidateColors() {
  colors_.clear();
  emit changed();
}

void ControlPalette::refreshPalette() {
  if (refreshing_) {
    return;
  }
  refreshing_ = true;
  // ComboBox owns its popup: inherit its palette through Qt's resolve masks,
  // rather than assigning a palette that would replace popup-local roles.
  if (source_ && inherit_from_) {
    source_->inheritPalette(inherit_from_->toQPalette());
  }
  palette_ = source_ ? source_->toQPalette() : QPalette{};
  refreshing_ = false;
  invalidateColors();
}

QPalette ControlPalette::appearancePalette() const {
  if (!defaults_) {
    defaults_ = Holonight::buildPalette(tokens_);
  }
  return *defaults_;
}

void ControlPalette::componentComplete() {
  auto* reader = Holonight::appearanceReaderForEngine(qmlEngine(this));
  const auto updateAppearance = [this, reader] {
    tokens_ = Holonight::ThemeResolver::resolve(reader->appearance());
    defaults_.reset();
    colors_.clear();
    appearance_palette_.fromQPalette(appearancePalette());
    emit changed();
  };
  connect(reader, &Holonight::AppearanceReader::paletteChanged, this, updateAppearance);
  updateAppearance();
}

bool ControlPalette::defaultDisabled() const {
  const auto defaults = appearancePalette();
  const std::array roles{static_cast<QPalette::ColorRole>(fill_role_), QPalette::Mid};
  return std::ranges::none_of(roles, [&](auto role) {
    return QGuiApplication::palette().isBrushSet(QPalette::Disabled, role) ||
           palette_.isBrushSet(QPalette::Disabled, role) ||
           palette_.color(QPalette::Disabled, role) != defaults.color(QPalette::Disabled, role);
  });
}
QVariantMap ControlPalette::colors() const {
  if (appearance_defaults_) {
    // Shared rows also run under Fusion. Application overrides can change
    // without changing the source palette, including just its resolve mask.
    const auto application = QGuiApplication::palette();
    if (colors_.isEmpty() || application_key_ != application.cacheKey() ||
        application_mask_ != application.resolveMask()) {
      application_key_ = application.cacheKey();
      application_mask_ = application.resolveMask();
      colors_ = computeColors(palette_.resolve(application.resolve(appearancePalette())));
    }
  } else if (colors_.isEmpty()) {
    colors_ = computeColors(palette_);
  }
  return colors_;
}

QVariantMap ControlPalette::computeColors(const QPalette& effective) const {
  const auto group = static_cast<QPalette::ColorGroup>(group_);
  const auto defaults = appearancePalette();
  const auto text = static_cast<QPalette::ColorRole>(text_role_);
  const auto fill = static_cast<QPalette::ColorRole>(fill_role_);
  auto color = [&](QPalette::ColorRole role) { return effective.color(group, role); };
  auto matches = [&](std::initializer_list<QPalette::ColorRole> roles) {
    return std::ranges::all_of(roles, [&](auto role) { return color(role) == defaults.color(group, role); });
  };
  QVariantMap result;
  result.insert(QStringLiteral("link"), color(QPalette::Link));
  auto overlay = [&](qreal opacity) {
    auto shadow = color(QPalette::Shadow);
    shadow.setAlphaF(static_cast<float>(shadow.alphaF() * opacity));
    return shadow;
  };
  result.insert(QStringLiteral("modalOverlay"), overlay(0.5));
  result.insert(QStringLiteral("modelessOverlay"), overlay(0.12));
  auto direct = [&](const char* name, QPalette::ColorRole role, const QColor& token) {
    result.insert(QLatin1String(name), matches({role}) ? token : color(role));
  };
  auto derived = [&](const char* name, QPalette::ColorRole first, QPalette::ColorRole second, qreal amount,
                     const QColor& token) {
    result.insert(QLatin1String(name), matches({first, second}) ? token : blend(color(first), color(second), amount));
  };
  direct("background", QPalette::Window, tokens_.background);
  direct("surface", QPalette::Base, tokens_.surface);
  direct("surfaceElevated", QPalette::AlternateBase, tokens_.surfaceElevated);
  direct("surfaceRaised", QPalette::Button, tokens_.surfaceRaised);
  const auto buttonFill = [&](bool pressed) {
    return Holonight::detail::interactionFill(tokens_.surfaceRaised, tokens_.textPrimary, pressed);
  };
  direct("buttonPressed", QPalette::Button, buttonFill(true));
  direct("disabledAccent", QPalette::Highlight, tokens_.textDisabled);
  direct("disabledOnPrimary", QPalette::HighlightedText, tokens_.textDisabled);
  direct("disabledBorder", QPalette::Mid, tokens_.textDisabled);
  direct("disabledThumb", QPalette::PlaceholderText, tokens_.textDisabled);
  direct("buttonText", QPalette::ButtonText, tokens_.textPrimary);
  result.insert(QStringLiteral("stepperDisabledText"), palette_.color(QPalette::Disabled, QPalette::ButtonText) ==
                                                               defaults.color(QPalette::Disabled, QPalette::ButtonText)
                                                           ? tokens_.textDisabled
                                                           : palette_.color(QPalette::Disabled, QPalette::ButtonText));
  direct("textPrimary", text, tokens_.textPrimary);
  direct("textDisabled", text, tokens_.textDisabled);
  direct("textMuted", QPalette::PlaceholderText, tokens_.textMuted);
  direct("primary", QPalette::Highlight, tokens_.primary);
  direct("onPrimary", QPalette::HighlightedText, tokens_.onPrimary);
  // An explicit Highlight is already a complete fill, including its alpha.
  const bool themedHighlight = matches({QPalette::Highlight});
  const auto rowFill = [&](const char* name, const QColor& tint) {
    result.insert(QLatin1String(name), themedHighlight ? tint : color(QPalette::Highlight));
  };
  rowFill("rowSelected", tokens_.surfaceSelected);
  rowFill("rowSelectedHover", tokens_.surfaceSelectedHover);
  auto pressed = tokens_.primary;
  pressed.setAlphaF(0.24);
  rowFill("rowSelectedPressed", pressed);
  QColor foreground = color(text);
  if (!matches({QPalette::HighlightedText})) {
    foreground = color(QPalette::HighlightedText);
  } else if (matches({text}) && themedHighlight) {
    foreground = Holonight::detail::selectionForeground(tokens_);
  }
  result.insert(QStringLiteral("rowForeground"), foreground);
  direct("borderPassive", QPalette::Mid, tokens_.borderPassive);
  result.insert(QStringLiteral("borderFocus"), tokens_.borderFocus);
  direct("borderActive", QPalette::Highlight, tokens_.borderActive);
  direct("tooltipBase", QPalette::ToolTipBase, tokens_.surfaceRaised);
  direct("tooltipText", QPalette::ToolTipText, tokens_.textPrimary);
  direct("selection", QPalette::Highlight, tokens_.primary);
  derived("buttonHover", QPalette::Button, QPalette::ButtonText, 0.1, buttonFill(false));
  derived("surfaceHover", fill, text, 0.1, tokens_.surfaceHover);
  derived("primaryHover", QPalette::Highlight, QPalette::HighlightedText, 0.1, tokens_.primaryHover);
  derived("primaryPressed", QPalette::Highlight, QPalette::Base, 0.2, tokens_.primaryPressed);
  derived("surfaceSelected", QPalette::Base, QPalette::Highlight, 0.12, tokens_.surfaceSelected);
  derived("surfaceSelectedHover", QPalette::Base, QPalette::Highlight, 0.2, tokens_.surfaceSelectedHover);
  derived("borderSubtle", QPalette::Mid, QPalette::Base, 0.5, tokens_.borderSubtle);
  result.insert(QStringLiteral("borderUrgent"), tokens_.borderUrgent);
  return result;
}
