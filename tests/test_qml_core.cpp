// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "qml_smoke_support.h"

using namespace SmokeSupport;

TEST_F(QmlSmoke, Core_ControlSizeAndMetricsContract) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQml
    import Holonight.Core
    QtObject {
      property int compact: HnControlSize.Compact
      property int normal: HnControlSize.Normal
      property int large: HnControlSize.Large
      property int hero: HnControlSize.Hero
      property int xs: HnControlSize.Xs
      property var heights: [HnMetrics.controlHeight(compact),
                             HnMetrics.controlHeight(normal),
                             HnMetrics.controlHeight(large),
                             HnMetrics.controlHeight(hero), HnMetrics.controlHeight(xs)]
      property var paddings: [HnMetrics.horizontalPadding(compact),
                              HnMetrics.horizontalPadding(normal),
                              HnMetrics.horizontalPadding(large),
                              HnMetrics.horizontalPadding(hero), HnMetrics.horizontalPadding(xs)]
      property var icons: [HnMetrics.iconSize(compact),
                           HnMetrics.iconSize(normal),
                           HnMetrics.iconSize(large),
                           HnMetrics.iconSize(hero), HnMetrics.iconSize(xs)]
      property var spacings: [HnMetrics.internalSpacing(compact),
                              HnMetrics.internalSpacing(normal),
                              HnMetrics.internalSpacing(large),
                              HnMetrics.internalSpacing(hero), HnMetrics.internalSpacing(xs)]
      property var headerHeights: [HnMetrics.headerHeightForSize(xs), HnMetrics.headerHeightForSize(compact),
                                   HnMetrics.headerHeightForSize(normal), HnMetrics.headerHeightForSize(large),
                                   HnMetrics.headerHeightForSize(hero)]
      property int invalidRole: HnMetrics.normalizedSizeRole(999)
      property int invalidHeight: HnMetrics.controlHeight(-1)
      property int headerHeight: HnMetrics.headerHeight
      property int appTitleIconSize: HnMetrics.appTitleIconSize
      property int appTitleIconSpacing: HnMetrics.appTitleIconSpacing
      property int appTitleTextSpacing: HnMetrics.appTitleTextSpacing
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_EQ(object->property("compact").toInt(), 0);
  EXPECT_EQ(object->property("normal").toInt(), 1);
  EXPECT_EQ(object->property("large").toInt(), 2);
  EXPECT_EQ(object->property("hero").toInt(), 3);
  EXPECT_EQ(object->property("xs").toInt(), 4);
  EXPECT_EQ(object->property("heights").toList(), QVariantList({28, 32, 40, 52, 24}));
  EXPECT_EQ(object->property("paddings").toList(), QVariantList({8, 8, 12, 16, 6}));
  EXPECT_EQ(object->property("icons").toList(), QVariantList({16, 16, 20, 24, 16}));
  EXPECT_EQ(object->property("spacings").toList(), QVariantList({4, 6, 8, 10, 4}));
  EXPECT_EQ(object->property("headerHeights").toList(), QVariantList({42, 48, 56, 64, 72}));
  EXPECT_EQ(object->property("invalidRole").toInt(), 1);
  EXPECT_EQ(object->property("invalidHeight").toInt(), 32);
  EXPECT_EQ(object->property("headerHeight").toInt(), 56);
  EXPECT_EQ(object->property("appTitleIconSize").toInt(), 32);
  EXPECT_EQ(object->property("appTitleIconSpacing").toInt(), 12);
  EXPECT_EQ(object->property("appTitleTextSpacing").toInt(), 8);
}

TEST_F(QmlSmoke, Core_MigratedTypesExposeCanonicalContracts) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property bool paletteValid: HoloniightPalette.background.valid
      property bool themeValid: HolonightTheme.uiFontSize > 0
      property bool appearanceValid: HnAppearance.resolve(HnSurfaceRole.Card, HnCornerStyle.Inherit,
                                                          80, 40, NaN, NaN, HnCornerMask.Inherit,
                                                          HnAppearance.revision).radius >= 0
      property bool profileValid: HnShapeProfile.resolve(HnSurfaceRole.Card, HnCornerStyle.Rounded,
                                                        80, 40, NaN, NaN).kind === HnShapeKind.Rounded
      property bool providerValid: HnIconProvider.sourceUrl("image://unknown/icon", 24, "white", "white", "white", "white", "white") === ""
      property int cornerMask: HnCornerMask.All
      property HnIcon icon: HnIcon {
        source: "file:///missing.svg"
        iconState: HnIcon.Active
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_TRUE(object->property("paletteValid").toBool());
  EXPECT_TRUE(object->property("themeValid").toBool());
  EXPECT_TRUE(object->property("appearanceValid").toBool());
  EXPECT_TRUE(object->property("profileValid").toBool());
  EXPECT_TRUE(object->property("providerValid").toBool());
  EXPECT_EQ(object->property("cornerMask").toInt(), 15);
  auto* icon = object->property("icon").value<QObject*>();
  ASSERT_NE(icon, nullptr);
  EXPECT_EQ(icon->property("iconState").toInt(), 3);
}

TEST_F(QmlSmoke, Core_HnLabelAndTypographyRoles) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property HnLabel bodyLabel: HnLabel {
        role: HnTypographyRole.Body
        rawText: "Body Text"
      }
      property HnLabel microLabel: HnLabel {
        role: HnTypographyRole.MicroHeader
        rawText: "CALENDAR"
        showPrefix: true
      }
      property HnLabel displayLabel: HnLabel {
        role: HnTypographyRole.Display
        rawText: "14°C"
      }
      property HnLabel codeLabel: HnLabel {
        role: HnTypographyRole.Code
        rawText: "code"
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* body = root->property("bodyLabel").value<QObject*>();
  auto* micro = root->property("microLabel").value<QObject*>();
  auto* display = root->property("displayLabel").value<QObject*>();
  auto* code = root->property("codeLabel").value<QObject*>();
  ASSERT_NE(body, nullptr);
  ASSERT_NE(micro, nullptr);
  ASSERT_NE(display, nullptr);
  ASSERT_NE(code, nullptr);

  EXPECT_EQ(body->property("role").toInt(), 4);
  EXPECT_EQ(micro->property("role").toInt(), 6);
  EXPECT_EQ(display->property("role").toInt(), 0);
  EXPECT_EQ(code->property("role").toInt(), 7);

  EXPECT_TRUE(micro->property("text").toString().contains(QStringLiteral("CALENDAR")));
  EXPECT_TRUE(micro->property("text").toString().contains(QStringLiteral("//")));
}

TEST_F(QmlSmoke, HnSurfaceFrame_ResolvesSemanticGeometry) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 200
      height: 100
      surfaceRole: HnSurfaceRole.Popup
      property bool fillMatchesPalette: fillColor === HoloniightPalette.surfaceRaised
      property bool borderMatchesPalette: borderColor === HoloniightPalette.borderPassive
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_EQ(object->property("shapeKind").toInt(), 2);
  EXPECT_DOUBLE_EQ(object->property("effectiveRadius").toDouble(), 12.0);
  EXPECT_DOUBLE_EQ(object->property("effectiveChamfer").toDouble(), 10.0);
  EXPECT_EQ(object->property("chamferedCorners").toInt(), 10);
  EXPECT_FALSE(object->property("pathData").toString().isEmpty());
  EXPECT_TRUE(object->property("fillMatchesPalette").toBool());
  EXPECT_TRUE(object->property("borderMatchesPalette").toBool());
  EXPECT_TRUE(std::isnan(object->property("radiusOverride").toDouble()));
  EXPECT_TRUE(std::isnan(object->property("chamferOverride").toDouble()));
  EXPECT_EQ(object->property("chamferedCornersOverride").toInt(), -1);
}

TEST_F(QmlSmoke, HnSurfaceFrame_UsesSemanticFillColorsAndAllowsOverrides) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    Item {
      property bool windowMatches: Qt.colorEqual(windowFrame.fillColor, HoloniightPalette.background)
      property bool panelMatches: Qt.colorEqual(panelFrame.fillColor, HoloniightPalette.surfaceRaised)
      property bool cardMatches: Qt.colorEqual(cardFrame.fillColor, HoloniightPalette.surfaceElevated)
      property bool tooltipMatches: Qt.colorEqual(tooltipFrame.fillColor, popupFrame.fillColor)
      property bool controlMatches: Qt.colorEqual(controlFrame.fillColor, HoloniightPalette.surface)
      property bool overrideMatches: Qt.colorEqual(overrideFrame.fillColor, "#123456")

      HnSurfaceFrame { id: windowFrame; surfaceRole: HnSurfaceRole.Window }
      HnSurfaceFrame { id: panelFrame; surfaceRole: HnSurfaceRole.Panel }
      HnSurfaceFrame { id: cardFrame; surfaceRole: HnSurfaceRole.Card }
      HnSurfaceFrame { id: popupFrame; surfaceRole: HnSurfaceRole.Popup }
      HnSurfaceFrame { id: tooltipFrame; surfaceRole: HnSurfaceRole.Tooltip }
      HnSurfaceFrame { id: controlFrame; surfaceRole: HnSurfaceRole.Control }
      HnSurfaceFrame { id: overrideFrame; surfaceRole: HnSurfaceRole.Card; fillColor: "#123456" }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_TRUE(object->property("windowMatches").toBool());
  EXPECT_TRUE(object->property("panelMatches").toBool());
  EXPECT_TRUE(object->property("cardMatches").toBool());
  EXPECT_TRUE(object->property("tooltipMatches").toBool());
  EXPECT_TRUE(object->property("controlMatches").toBool());
  EXPECT_TRUE(object->property("overrideMatches").toBool());
}

TEST_F(QmlSmoke, HnSurfaceFrame_ClampsGeometryAndAppliesOverrides) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 10
      height: 6
      borderWidth: 1
      surfaceRole: HnSurfaceRole.Panel
      radiusOverride: 20
      chamferOverride: 20
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_DOUBLE_EQ(object->property("effectiveRadius").toDouble(), 2.5);
  EXPECT_DOUBLE_EQ(object->property("effectiveChamfer").toDouble(), 2.5);
}

TEST_F(QmlSmoke, HnSurfaceFrame_AppliesDirectionalAndArbitraryCornerMasks) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    Item {
      property int leftCorners: leftPanel.chamferedCorners
      property int leftKind: leftPanel.shapeKind
      property int rightCorners: rightPanel.chamferedCorners
      property int oneChamferCorners: oneChamfer.chamferedCorners
      property int threeChamferCorners: threeChamfer.chamferedCorners

      HnSurfaceFrame {
        id: leftPanel
        width: 100
        height: 60
        surfaceRole: HnSurfaceRole.Panel
        chamferedCornersOverride: HnCornerMask.TopRight | HnCornerMask.BottomRight
      }
      HnSurfaceFrame {
        id: rightPanel
        width: 100
        height: 60
        surfaceRole: HnSurfaceRole.Panel
        chamferedCornersOverride: HnCornerMask.TopLeft | HnCornerMask.BottomLeft
      }
      HnSurfaceFrame {
        id: oneChamfer
        width: 100
        height: 60
        chamferedCornersOverride: HnCornerMask.TopRight
      }
      HnSurfaceFrame {
        id: threeChamfer
        width: 100
        height: 60
        chamferedCornersOverride: HnCornerMask.All & ~HnCornerMask.BottomLeft
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_EQ(object->property("leftCorners").toInt(), 6);
  EXPECT_EQ(object->property("leftKind").toInt(), 2);
  EXPECT_EQ(object->property("rightCorners").toInt(), 9);
  EXPECT_EQ(object->property("oneChamferCorners").toInt(), 2);
  EXPECT_EQ(object->property("threeChamferCorners").toInt(), 7);
}

TEST_F(QmlSmoke, HnSurfaceFrame_InvalidCornerMaskInheritsResolvedTopology) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 100
      height: 60
      surfaceRole: HnSurfaceRole.Popup
      chamferedCornersOverride: 16
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_EQ(object->property("shapeKind").toInt(), 2);
  EXPECT_EQ(object->property("chamferedCorners").toInt(), 10);
}

TEST_F(QmlSmoke, HnSurfaceFrame_PillRadiusUsesDrawableHeight) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 80
      height: 25
      borderWidth: 1
      surfaceRole: HnSurfaceRole.Pill
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_EQ(object->property("shapeKind").toInt(), 3);
  EXPECT_DOUBLE_EQ(object->property("effectiveRadius").toDouble(), 12.0);
}

TEST_F(QmlSmoke, HnSurfaceFrame_InvalidEnumsFallBackToCardAndInheritedStyle) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 100
      height: 50
      borderWidth: 0
      surfaceRole: 999
      cornerStyleOverride: 999
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  EXPECT_EQ(object->property("shapeKind").toInt(), 0);
  EXPECT_DOUBLE_EQ(object->property("effectiveRadius").toDouble(), 8.0);
  EXPECT_DOUBLE_EQ(object->property("effectiveChamfer").toDouble(), 4.0);
}

TEST_F(QmlSmoke, HnSurfaceFrame_LoadsEveryRoleAndStyle) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    Item {
      id: matrixRoot
      width: 400
      height: 400
      property var roles: [HnSurfaceRole.Window, HnSurfaceRole.Panel, HnSurfaceRole.Popup,
                           HnSurfaceRole.Card, HnSurfaceRole.Menu, HnSurfaceRole.Tooltip,
                           HnSurfaceRole.Control, HnSurfaceRole.Pill, HnSurfaceRole.Hud,
                           HnSurfaceRole.WorkspaceIndicator]
      property var styles: [HnCornerStyle.Hybrid, HnCornerStyle.Rounded, HnCornerStyle.Chamfered]

      Repeater {
        model: matrixRoot.roles.length * matrixRoot.styles.length
        HnSurfaceFrame {
          required property int index
          width: 32.5
          height: 17.5
          surfaceRole: matrixRoot.roles[index % matrixRoot.roles.length]
          cornerStyleOverride: matrixRoot.styles[Math.floor(index / matrixRoot.roles.length)]
        }
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
}

TEST_F(QmlSmoke, HnSurfaceFrame_ParentsConsumerContent) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    HnSurfaceFrame {
      width: 100
      height: 50
      Item { objectName: "consumerContent" }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  auto* content = object->findChild<QObject*>(QStringLiteral("consumerContent"));
  ASSERT_NE(content, nullptr);
  QQuickItem* content_item = qobject_cast<QQuickItem*>(content);
  QQuickItem* frame_item = qobject_cast<QQuickItem*>(object.get());
  ASSERT_NE(content_item, nullptr);
  ASSERT_NE(frame_item, nullptr);
  EXPECT_NE(content_item->parentItem(), frame_item);
}
