// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#pragma once
#include "holonight/palette.h"

#include <QObject>
#include <QPalette>
#include <QQmlParserStatus>
#include <QVariantMap>
#include <QtQml/qqml.h>
#include <QtQuick/private/qquickpalette_p.h>

#include <optional>

class ControlPalette : public QObject, public QQmlParserStatus {
  Q_OBJECT
  QML_ELEMENT
  Q_INTERFACES(QQmlParserStatus)
  Q_PROPERTY(QQuickPalette* palette READ palette WRITE setPalette NOTIFY changed)
  Q_PROPERTY(QQuickPalette* inheritFrom READ inheritFrom WRITE setInheritFrom NOTIFY changed)
  Q_PROPERTY(int colorGroup READ colorGroup WRITE setColorGroup NOTIFY changed)
  Q_PROPERTY(int textRole READ textRole WRITE setTextRole NOTIFY changed)
  Q_PROPERTY(int fillRole READ fillRole WRITE setFillRole NOTIFY changed)
  Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
  Q_PROPERTY(QQuickPalette* appearancePalette READ qmlAppearancePalette NOTIFY changed)
  Q_PROPERTY(bool appearanceDefaults READ appearanceDefaults WRITE setAppearanceDefaults NOTIFY changed)
  Q_PROPERTY(bool defaultDisabled READ defaultDisabled NOTIFY changed)
 public:
  // Preserve the public enum representation and existing Qt/API compatibility.
  // NOLINTNEXTLINE(performance-enum-size,cppcoreguidelines-use-enum-class)
  enum ColorGroup { Active = QPalette::Active, Disabled = QPalette::Disabled, Inactive = QPalette::Inactive };
  Q_ENUM(ColorGroup)
  // Preserve the public enum representation and existing Qt/API compatibility.
  // NOLINTNEXTLINE(performance-enum-size,cppcoreguidelines-use-enum-class)
  enum Role {
    WindowText = QPalette::WindowText,
    Text = QPalette::Text,
    ButtonText = QPalette::ButtonText,
    Base = QPalette::Base,
    Button = QPalette::Button,
  };
  Q_ENUM(Role)
  explicit ControlPalette(QObject* parent = nullptr) : QObject(parent) {}
  [[nodiscard]] QQuickPalette* palette() const { return source_; }
  void setPalette(QQuickPalette* palette);
  [[nodiscard]] QQuickPalette* inheritFrom() const { return inherit_from_; }
  void setInheritFrom(QQuickPalette* palette);
  [[nodiscard]] int colorGroup() const { return group_; }
  void setColorGroup(int value);
  [[nodiscard]] int textRole() const { return text_role_; }
  void setTextRole(int value);
  [[nodiscard]] int fillRole() const { return fill_role_; }
  void setFillRole(int value);
  [[nodiscard]] bool appearanceDefaults() const { return appearance_defaults_; }
  void setAppearanceDefaults(bool value);
  void classBegin() override {}
  void componentComplete() override;
  [[nodiscard]] QVariantMap colors() const;
  QQuickPalette* qmlAppearancePalette() { return &appearance_palette_; }
  [[nodiscard]] QPalette appearancePalette() const;
  [[nodiscard]] bool defaultDisabled() const;
 signals:
  void changed();

 private:
  void refreshPalette();
  void invalidateColors();
  [[nodiscard]] QVariantMap computeColors(const QPalette& effective) const;
  mutable QVariantMap colors_;
  mutable qint64 application_key_ = 0;
  mutable QPalette::ResolveMask application_mask_ = 0;
  bool appearance_defaults_ = false;
  bool refreshing_ = false;
  QPointer<QQuickPalette> inherit_from_;
  QQuickPalette appearance_palette_;
  QPointer<QQuickPalette> source_;
  QPalette palette_;
  mutable std::optional<QPalette> defaults_;
  int group_ = QPalette::Active;
  int text_role_ = QPalette::WindowText;
  int fill_role_ = QPalette::Base;
  Holonight::ColorTokens tokens_ = Holonight::tokensForScheme(Holonight::ThemeSchemeKind::HoloNightDark);
};
