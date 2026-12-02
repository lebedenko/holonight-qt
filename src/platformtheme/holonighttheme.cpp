// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "holonighttheme.h"

#include "hniconengine.h"
#include "holonight/palette.h"
#include "portalfiledialog.h"
#include "themeresolver.h"

#include <QCoreApplication>
#include <QIcon>
#include <QPixmapCache>
#include <QStandardPaths>
#include <QVariant>
#include <qpa/qwindowsysteminterface.h>

HoloniightTheme::HoloniightTheme()
    : config_{appearance_reader_.appearance()},
      color_mode_{config_.color_mode},
      palette_{Holonight::buildPalette(Holonight::ThemeResolver::resolve(config_))},
      font_system_{config_.ui_font, config_.bodySize()},
      font_title_{config_.title_font, config_.title_font_size},
      font_fixed_{config_.monospace_font, config_.monospace_font_size},
      font_small_{config_.ui_font, config_.captionSize()},
      font_mini_{config_.ui_font, (std::max)(6, config_.bodySize() - 2)} {
  QIcon::setFallbackThemeName(config_.fallback_icon_theme);
  QObject::connect(&appearance_reader_, &Holonight::AppearanceReader::appearanceChanged, &appearance_reader_,
                   [this] { refreshPalette(); });
}

void HoloniightTheme::refreshPalette() {
  const auto& appearance = appearance_reader_.appearance();
  const QPalette palette = Holonight::buildPalette(Holonight::ThemeResolver::resolve(appearance));
  const bool icons_changed =
      config_.icon_theme != appearance.icon_theme || config_.fallback_icon_theme != appearance.fallback_icon_theme;
  const bool fonts_changed = config_.ui_font != appearance.ui_font || config_.bodySize() != appearance.bodySize() ||
                             config_.title_font != appearance.title_font ||
                             config_.title_font_size != appearance.title_font_size ||
                             config_.monospace_font != appearance.monospace_font ||
                             config_.monospace_font_size != appearance.monospace_font_size;
  if (palette == palette_ && appearance.color_mode == color_mode_ && !icons_changed && !fonts_changed) {
    return;
  }
  // Leave QIcon's explicit primary-theme override untouched; Qt reads the system hint.
  if (QIcon::fallbackThemeName() == config_.fallback_icon_theme) {
    QIcon::setFallbackThemeName(appearance.fallback_icon_theme);
  }
  font_system_ = QFont(appearance.ui_font, appearance.bodySize());
  font_title_ = QFont(appearance.title_font, appearance.title_font_size);
  font_fixed_ = QFont(appearance.monospace_font, appearance.monospace_font_size);
  font_small_ = QFont(appearance.ui_font, appearance.captionSize());
  font_mini_ = QFont(appearance.ui_font, (std::max)(6, appearance.bodySize() - 2));
  // Synchronize the engine's separate reader before notifying icon consumers.
  if (palette != palette_ || icons_changed) {
    Holonight::HnIconEngine::refreshAppearance();
    QPixmapCache::clear();
  }
  config_ = appearance;
  palette_ = palette;
  color_mode_ = appearance.color_mode;
  // Qt reads these caches when handling the queued theme change.
  if (!QCoreApplication::startingUp() && !QCoreApplication::closingDown()) {
    QWindowSystemInterface::handleThemeChange<QWindowSystemInterface::AsynchronousDelivery>();
  }
}

const QPalette* HoloniightTheme::palette(Palette /*type*/) const { return &palette_; }

QVariant HoloniightTheme::themeHint(ThemeHint hint) const {
  switch (hint) {
    case UiEffects:
      return QPlatformTheme::themeHint(hint).toInt() | HoverEffect;
    case StyleNames:
      return QStringList{QStringLiteral("Holonight"), QStringLiteral("Fusion")};
    case SystemIconThemeName:
      return config_.icon_theme;
    case SystemIconFallbackThemeName:
      return config_.fallback_icon_theme;
    case IconThemeSearchPaths: {
      static const QStringList kIconThemeSearchPaths = [] {
        QStringList paths;
        const auto dataDirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
        for (const QString& dir : dataDirs) {
          paths << dir + QStringLiteral("/icons");
        }
        paths << QStringLiteral(":/icons");
        return paths;
      }();
      return kIconThemeSearchPaths;
    }
    case IconFallbackSearchPaths: {
      QStringList paths;
      const auto data_dirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
      for (const QString& dir : data_dirs) {
        paths << dir + QStringLiteral("/pixmaps");
      }
      paths << QStringLiteral("/usr/share/pixmaps") << QStringLiteral(":/holonight/platformtheme/pixmaps");
      paths.removeDuplicates();
      return paths;
    }
    default:
      return QPlatformTheme::themeHint(hint);
  }
}

Qt::ColorScheme HoloniightTheme::colorScheme() const {
  return color_mode_ == Holonight::ColorMode::Light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark;
}

const QFont* HoloniightTheme::font(Font type) const {
  switch (type) {
    case SystemFont:
      return &font_system_;
    case TitleBarFont:
      return &font_title_;
    case FixedFont:
      return &font_fixed_;
    case SmallFont:
      return &font_small_;
    case MiniFont:
      return &font_mini_;
    default:
      return QPlatformTheme::font(type);
  }
}

QIconEngine* HoloniightTheme::createIconEngine(const QString& icon_name) const {
  return new Holonight::HnIconEngine{icon_name};
}

bool HoloniightTheme::usePlatformNativeDialog(DialogType type) const {
  return type == FileDialog && !QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
}

QPlatformDialogHelper* HoloniightTheme::createPlatformDialogHelper(DialogType type) const {
  return usePlatformNativeDialog(type) ? new PortalFileDialog : nullptr;
}
