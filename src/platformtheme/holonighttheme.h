// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once

#include "holonight/appearance_reader.h"

#include <QFont>
#include <qpa/qplatformtheme.h>

class HoloniightTheme : public QPlatformTheme {
 public:
  HoloniightTheme();
  ~HoloniightTheme() override = default;
  Q_DISABLE_COPY_MOVE(HoloniightTheme)

  [[nodiscard]] const QPalette* palette(Palette type = SystemPalette) const override;
  [[nodiscard]] QVariant themeHint(ThemeHint hint) const override;
  [[nodiscard]] Qt::ColorScheme colorScheme() const override;
  [[nodiscard]] const QFont* font(Font type = SystemFont) const override;
  [[nodiscard]] QIconEngine* createIconEngine(const QString& icon_name) const override;

  [[nodiscard]] bool usePlatformNativeDialog(DialogType type) const override;
  [[nodiscard]] QPlatformDialogHelper* createPlatformDialogHelper(DialogType type) const override;

 private:
  void refreshPalette();

  QObject subscription_;
  Holonight::AppearanceReader* appearance_reader_;
  Holonight::ResolvedAppearance config_;
  Holonight::ColorMode color_mode_;
  QPalette palette_;
  QFont font_system_;
  QFont font_title_;
  QFont font_fixed_;
  QFont font_small_;
  QFont font_mini_;
};
