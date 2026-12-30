// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "qml_smoke_support.h"

using namespace SmokeSupport;

TEST_F(QmlSmoke, HnAppearance_ReloadsExistingSurfaceFrame) {
  EnvGuard appearanceFileGuard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 200
      height: 100
      surfaceRole: HnSurfaceRole.Card
      chamferedCornersOverride: HnCornerMask.TopRight
      property int appearanceRevisionValue: HnAppearance.revision
      function reloadAppearance() { HnAppearance.reload() }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("shapeKind").toInt(), 2);
  EXPECT_DOUBLE_EQ(object->property("effectiveRadius").toDouble(), 8.0);
  EXPECT_EQ(object->property("chamferedCorners").toInt(), 2);

  writeAppearance(path, "holonight-dark", "blue", "Inter", 12, HoloNight::Config::ShapeStyle::Chamfered, 2.0);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadAppearance"));
  QCoreApplication::processEvents();

  EXPECT_EQ(object->property("appearanceRevisionValue").toInt(), 1);
  EXPECT_EQ(object->property("shapeKind").toInt(), 2);
  EXPECT_EQ(object->property("chamferedCorners").toInt(), 2);
  EXPECT_DOUBLE_EQ(object->property("effectiveRadius").toDouble(), 16.0);
  EXPECT_DOUBLE_EQ(object->property("effectiveChamfer").toDouble(), 8.0);
}

TEST_F(QmlSmoke, Button_ReloadsSemanticRadiusFromAppearance) {
  EnvGuard appearanceFileGuard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    import Holonight.Core
    Button {
      width: 100
      height: 32
      property real backgroundRadius: background.radius
      function reloadAppearance() { HnAppearance.reload() }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_DOUBLE_EQ(object->property("backgroundRadius").toDouble(), 6.0);

  writeAppearance(path, "holonight-dark", "blue", "Inter", 12, HoloNight::Config::ShapeStyle::Inherit, 2.0);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadAppearance"));
  QCoreApplication::processEvents();

  EXPECT_DOUBLE_EQ(object->property("backgroundRadius").toDouble(), 12.0);
}

TEST_F(QmlSmoke, HnAppearance_RoundedRadiusUsesSemanticRoles) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property real controlRadius: HnAppearance.roundedRadius(HnSurfaceRole.Control, 100, 32)
      property real popupRadius: HnAppearance.roundedRadius(HnSurfaceRole.Popup, 100, 60)
      property real tooltipRadius: HnAppearance.roundedRadius(HnSurfaceRole.Tooltip, 100, 30)
      property real clampedRadius: HnAppearance.roundedRadius(HnSurfaceRole.Popup, 8, 6)
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_DOUBLE_EQ(object->property("controlRadius").toDouble(), 6.0);
  EXPECT_DOUBLE_EQ(object->property("popupRadius").toDouble(), 12.0);
  EXPECT_DOUBLE_EQ(object->property("tooltipRadius").toDouble(), 6.0);
  EXPECT_DOUBLE_EQ(object->property("clampedRadius").toDouble(), 3.0);
}

TEST_F(QmlSmoke, HoloniightPalette_PrimaryIsValid) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item { property color c: HoloniightPalette.primary }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
}

TEST_F(QmlSmoke, HoloniightPalette_DesignSystemAccentsAreValid) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property color cyan: HoloniightPalette.accentCyan
      property color blue: HoloniightPalette.accentBlue
      property color violet: HoloniightPalette.accentViolet
      property color yellow: HoloniightPalette.accentYellow
      property color subtle: HoloniightPalette.textSubtle
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
}

TEST_F(QmlSmoke, HoloniightPalette_CanonicalPropertiesAreValid) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property color background: HoloniightPalette.background
      property color surfaceElevated: HoloniightPalette.surfaceElevated
      property color surfaceRaised: HoloniightPalette.surfaceRaised
      property color textPrimary: HoloniightPalette.textPrimary
      property color textSecondary: HoloniightPalette.textSecondary
      property color textMuted: HoloniightPalette.textMuted
      property color textDisabled: HoloniightPalette.textDisabled
      property color textAccent: HoloniightPalette.textAccent
      property color borderSubtle: HoloniightPalette.borderSubtle
      property color borderStrong: HoloniightPalette.borderStrong
      property color hoverOverlay: HoloniightPalette.hoverOverlay
      property int focusBorderWidth: HnMetrics.focusBorderWidth
      property color ansiBlue: HoloniightPalette.ansiBlue
      property color ansiBrightWhite: HoloniightPalette.ansiBrightWhite
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
}

TEST_F(QmlSmoke, HoloniightPalette_ReloadEmitsNotificationOnChange) {
  EnvGuard guard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  // Force singleton creation in dark mode first.
  {
    QQmlComponent init = QQmlComponent{&engine_};
    init.setData(R"(import QtQuick; import Holonight.Core; Item { property color c: HoloniightPalette.primary })",
                 QUrl{});
    std::unique_ptr<QObject> tmp{init.create()};
    ASSERT_NE(tmp, nullptr);
  }

  writeAppearance(path, "holonight-light");

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property int changedCount: 0
      Connections {
        target: HoloniightPalette
        function onPaletteChanged() { changedCount += 1 }
      }
      Component.onCompleted: HoloniightPalette.reload()
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_GE(object->property("changedCount").toInt(), 1);
}

TEST_F(QmlSmoke, HoloniightPalette_TranslucentColorsFollowLiveSchemeChanges) {
  EnvGuard guard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    QtObject {
      readonly property color border: HoloniightPalette.borderHover
      readonly property color hover: HoloniightPalette.hoverOverlay
      readonly property color pressed: HoloniightPalette.pressedOverlay
      readonly property color disabled: HoloniightPalette.disabledOverlay
      function reload() { HoloniightPalette.reload() }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  const auto expectDark = [&] {
    EXPECT_EQ(object->property("border").value<QColor>(), QColor(86, 215, 255, 85));
    EXPECT_EQ(object->property("hover").value<QColor>(), QColor(86, 215, 255, 18));
    EXPECT_EQ(object->property("pressed").value<QColor>(), QColor(86, 215, 255, 34));
    EXPECT_EQ(object->property("disabled").value<QColor>(), QColor(12, 17, 24, 128));
  };
  expectDark();
  writeAppearance(path, "holonight-light", "violet");
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reload"));
  EXPECT_EQ(object->property("border").value<QColor>(), QColor(0, 168, 216, 51));
  EXPECT_EQ(object->property("hover").value<QColor>(), QColor(0, 168, 216, 18));
  EXPECT_EQ(object->property("pressed").value<QColor>(), QColor(0, 168, 216, 34));
  EXPECT_EQ(object->property("disabled").value<QColor>(), QColor(231, 238, 245, 128));

  writeAppearance(path);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reload"));
  expectDark();
}

TEST_F(QmlSmoke, HoloniightPalette_ReloadUsesCanonicalLightScheme) {
  EnvGuard guard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path, "holonight-light");
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property color background: HoloniightPalette.background
      Component.onCompleted: {
        HoloniightPalette.reload()
        background = HoloniightPalette.background
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("background").value<QColor>(), QColor(QStringLiteral("#E7EEF5")));
}

TEST_F(QmlSmoke, HoloniightPalette_ReloadUsesSchemeBeforeModeAndAppliesAccent) {
  EnvGuard configGuard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path, "holonight-light", "blue");
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property color background: "transparent"
      property color primary: "transparent"
      property color brandForeground: "transparent"
      Component.onCompleted: {
        HoloniightPalette.reload()
        background = HoloniightPalette.background
        primary = HoloniightPalette.primary
        brandForeground = HoloniightPalette.brandForeground
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("background").value<QColor>(), QColor(QStringLiteral("#E7EEF5")));
  EXPECT_EQ(object->property("primary").value<QColor>(), QColor(QStringLiteral("#3e7bdb")));
  EXPECT_EQ(object->property("brandForeground").value<QColor>(), QColor(QStringLiteral("#685BBD")));
}

TEST_F(QmlSmoke, HoloniightPalette_WatchesCanonicalAppearanceChanges) {
  EnvGuard configGuard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property color background: HoloniightPalette.background
      Connections {
        target: HoloniightPalette
        function onPaletteChanged() { background = HoloniightPalette.background }
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("background").value<QColor>(), QColor(QStringLiteral("#0C1118")));

  writeAppearance(path, "holonight-light");
  EXPECT_TRUE(waitForPropertyColor(object.get(), "background", QColor(QStringLiteral("#E7EEF5"))));
}

TEST_F(QmlSmoke, AppearanceSingletonsPublishOneEngineLocalRevision) {
  EnvGuard guard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property int appearanceRevision: HnAppearance.revision
      property int paletteRevision: HoloniightPalette.revision
      property color background: HoloniightPalette.background
      property string uiFont: HolonightTheme.uiFont
      function reloadAppearance() { HnAppearance.reload() }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  writeAppearance(path, "holonight-light", "blue", "Shared Sans", 14);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadAppearance"));
  QCoreApplication::processEvents();

  EXPECT_EQ(object->property("appearanceRevision").toInt(), 1);
  EXPECT_EQ(object->property("paletteRevision").toInt(), 1);
  EXPECT_EQ(object->property("background").value<QColor>(), QColor(QStringLiteral("#E7EEF5")));
  EXPECT_EQ(object->property("uiFont").toString(), QStringLiteral("Shared Sans"));
}

TEST_F(QmlSmoke, HolonightTheme_ConfigPropertiesAreValid) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property string iconTheme: HolonightTheme.iconTheme
      property string uiFont: HolonightTheme.uiFont
      property int bodySize: HolonightTheme.bodySize
      property int captionSize: HolonightTheme.captionSize
      property int appTitleSize: HolonightTheme.appTitleSize
      property color brandForeground: HoloniightPalette.brandForeground
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("appTitleSize").toInt(), 16);
  EXPECT_EQ(object->property("brandForeground").value<QColor>(), QColor(QStringLiteral("#907FFF")));
}

TEST_F(QmlSmoke, HolonightTheme_ReloadUpdatesExistingLabelTypography) {
  EnvGuard guard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path, "holonight-dark", "blue", "Initial Sans", 10);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      HnLabel { id: label; rawText: "Existing label" }
      property string labelFamily: label.font.family
      property real labelSize: label.font.pointSize
      function reloadTheme() { HolonightTheme.reload() }
      Component.onCompleted: reloadTheme()
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("labelFamily").toString(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(object->property("labelSize").toInt(), 10);

  writeAppearance(path, "holonight-dark", "blue", "Reloaded Sans", 14);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadTheme"));
  QCoreApplication::processEvents();

  EXPECT_EQ(object->property("labelFamily").toString(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(object->property("labelSize").toInt(), 14);
}

TEST_F(QmlSmoke, HolonightTheme_ReloadUpdatesSharedControlsTypography) {
  EnvGuard guard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path, "holonight-dark", "blue", "Initial Sans", 10);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight
    import Holonight.Controls
    Item {
      id: container
      Button { id: btn; objectName: "btn"; text: "Button" }
      HnNavigationDelegate { id: nav; objectName: "nav"; title: "Nav Title"; badgeText: "Badge" }
      HnSettingsRow { id: row; objectName: "row"; titleText: "Row Title"; descriptionText: "Row Description" }
      HnStatusIndicator { id: status; objectName: "status"; text: "Status Text" }
      CheckBox { id: check; objectName: "check"; text: "CheckBox" }

      function reloadTheme() { HolonightTheme.reload() }
      Component.onCompleted: reloadTheme()
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  auto* btn = object->findChild<QObject*>(QStringLiteral("btn"));
  auto* nav = object->findChild<QObject*>(QStringLiteral("nav"));
  auto* row = object->findChild<QObject*>(QStringLiteral("row"));
  auto* status = object->findChild<QObject*>(QStringLiteral("status"));
  auto* check = object->findChild<QObject*>(QStringLiteral("check"));

  ASSERT_NE(btn, nullptr);
  ASSERT_NE(nav, nullptr);
  ASSERT_NE(row, nullptr);
  ASSERT_NE(status, nullptr);
  ASSERT_NE(check, nullptr);

  auto* nav_title = nav->findChild<QObject*>(QStringLiteral("hnNavigationDelegateTitle"));
  auto* row_title = row->findChild<QObject*>(QStringLiteral("hnSettingsRowTitle"));
  auto* row_desc = row->findChild<QObject*>(QStringLiteral("hnSettingsRowDescription"));
  auto* status_text = status->findChild<QObject*>(QStringLiteral("hnStatusIndicatorText"));

  ASSERT_NE(nav_title, nullptr);
  ASSERT_NE(row_title, nullptr);
  ASSERT_NE(row_desc, nullptr);
  ASSERT_NE(status_text, nullptr);

  // Initial expectations
  EXPECT_EQ(btn->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(btn->property("font").value<QFont>().pointSize(), 10);
  EXPECT_EQ(nav_title->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(nav_title->property("font").value<QFont>().pointSize(), 10);
  EXPECT_EQ(row_title->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(row_title->property("font").value<QFont>().pointSize(), 10);
  EXPECT_EQ(row_desc->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(status_text->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(check->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(check->property("font").value<QFont>().pointSize(), 10);

  // Update theme configuration file and reload
  writeAppearance(path, "holonight-dark", "blue", "Reloaded Sans", 14);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadTheme"));
  QCoreApplication::processEvents();

  // Reloaded expectations (existing instances updated without recreation)
  EXPECT_EQ(btn->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(btn->property("font").value<QFont>().pointSize(), 14);
  EXPECT_EQ(nav_title->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(nav_title->property("font").value<QFont>().pointSize(), 14);
  EXPECT_EQ(row_title->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(row_title->property("font").value<QFont>().pointSize(), 14);
  EXPECT_EQ(row_desc->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(status_text->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(check->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(check->property("font").value<QFont>().pointSize(), 14);
}

TEST_F(QmlSmoke, HolonightTheme_ExplicitFontOverridesPreservedOnReload) {
  EnvGuard guard = EnvGuard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("appearance.toml"));
  writeAppearance(path, "holonight-dark", "blue", "Initial Sans", 10);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());

  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight
    import Holonight.Controls
    Item {
      Button { id: btn; objectName: "customBtn"; font.pointSize: 22 }
      HnNavigationDelegate { id: nav; objectName: "customNav"; font.family: "Custom Nav Font"; title: "Nav" }
      HnCardDelegate { id: card; objectName: "customCard"; font.pointSize: 18; title: "Card" }

      function reloadTheme() { HolonightTheme.reload() }
      Component.onCompleted: reloadTheme()
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  auto* custom_btn = object->findChild<QObject*>(QStringLiteral("customBtn"));
  auto* custom_nav = object->findChild<QObject*>(QStringLiteral("customNav"));
  auto* custom_card = object->findChild<QObject*>(QStringLiteral("customCard"));

  ASSERT_NE(custom_btn, nullptr);
  ASSERT_NE(custom_nav, nullptr);
  ASSERT_NE(custom_card, nullptr);

  EXPECT_EQ(custom_btn->property("font").value<QFont>().pointSize(), 22);
  EXPECT_EQ(custom_btn->property("font").value<QFont>().family(), QStringLiteral("Initial Sans"));
  EXPECT_EQ(custom_nav->property("font").value<QFont>().family(), QStringLiteral("Custom Nav Font"));
  EXPECT_EQ(custom_card->property("font").value<QFont>().pointSize(), 18);

  // Reload theme
  writeAppearance(path, "holonight-dark", "blue", "Reloaded Sans", 14);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadTheme"));
  QCoreApplication::processEvents();

  // Explicit font overrides are preserved!
  EXPECT_EQ(custom_btn->property("font").value<QFont>().pointSize(), 22);
  EXPECT_EQ(custom_btn->property("font").value<QFont>().family(), QStringLiteral("Reloaded Sans"));
  EXPECT_EQ(custom_nav->property("font").value<QFont>().family(), QStringLiteral("Custom Nav Font"));
  EXPECT_EQ(custom_card->property("font").value<QFont>().pointSize(), 18);
}

TEST_F(QmlSmoke, HolonightTheme_CatalogPropertiesAreReadable) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property int familyCount: HolonightTheme.themeFamilies.length
      property int variantCount: HolonightTheme.themeVariants.length
      property var accents: HolonightTheme.accentOptionsForScheme("holonight-latte")
      property string firstAccentId: accents[0].id
      property color firstAccentColor: accents[0].color
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_EQ(object->property("familyCount").toInt(), 8);
  EXPECT_EQ(object->property("variantCount").toInt(), 16);
  EXPECT_EQ(object->property("firstAccentId").toString(), QStringLiteral("cyan"));
  EXPECT_TRUE(object->property("firstAccentColor").value<QColor>().isValid());
}

TEST_F(QmlSmoke, HoloniightPalette_SharedUpdatesSurviveEngineDestruction) {
  EnvGuard guard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString path = directory.filePath("appearance.toml");
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toUtf8());

  const auto paletteFor = [](QQmlEngine& engine) {
    QQmlComponent component(&engine);
    component.setData("import QtQuick; import Holonight.Core; QtObject { property QtObject colors: HoloniightPalette }",
                      {});
    std::unique_ptr<QObject> object(component.create());
    return object ? object->property("colors").value<QObject*>() : nullptr;
  };
  auto* palette = paletteFor(engine_);
  ASSERT_NE(palette, nullptr);
  const auto* meta = palette->metaObject();
  for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
    const auto property = meta->property(i);
    EXPECT_EQ(property.notifySignal().name(), "paletteChanged") << property.name();
  }
  QSignalSpy changes(palette, SIGNAL(paletteChanged()));
  QPointer<QObject> other;
  {
    QQmlEngine second;
    second.setImportPathList(engine_.importPathList());
    other = paletteFor(second);
    ASSERT_TRUE(other);
    EXPECT_NE(other.data(), palette);
    writeAppearance(path, "holonight-light", "violet");
    ASSERT_TRUE(QMetaObject::invokeMethod(other, "reload"));
    EXPECT_EQ(changes.size(), 1);
    EXPECT_EQ(other->property("primary"), palette->property("primary"));
    auto config = HoloNight::Config::defaults();
    config.theme.scheme = "holonight-light";
    config.theme.accent = "violet";
    const auto tokens = Holonight::ThemeResolver::resolve(*Holonight::resolveAppearance(config).value);
    EXPECT_EQ(palette->property("primary").value<QColor>(), tokens.primary);
    EXPECT_EQ(palette->property("onPrimary").value<QColor>(), tokens.onPrimary);
    EXPECT_EQ(palette->property("surfaceSelectedHover").value<QColor>(), tokens.surfaceSelectedHover);
    EXPECT_EQ(palette->property("borderUrgent").value<QColor>(), tokens.borderUrgent);
    EXPECT_EQ(palette->property("selectionIndicator").value<QColor>(), tokens.selectionIndicator);
    EXPECT_EQ(palette->property("workspaceActive").value<QColor>(), tokens.workspaceActive);
    EXPECT_EQ(palette->property("pressedOverlay").value<QColor>(), tokens.pressedOverlay);
  }
  EXPECT_TRUE(other.isNull());
  ASSERT_TRUE(QMetaObject::invokeMethod(palette, "reload"));
  EXPECT_EQ(changes.size(), 1);
  writeAppearance(path);
  ASSERT_TRUE(QMetaObject::invokeMethod(palette, "reload"));
  EXPECT_EQ(changes.size(), 2);
  EXPECT_EQ(palette->property("primary").value<QColor>(), canonicalDefaultTokens().primary);
}
