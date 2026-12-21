// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "qml_smoke_support.h"

using namespace SmokeSupport;

TEST_F(QmlSmoke, ComboBox_InstantiatesAndOpensPopup) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Window {
      width: 320
      height: 240
      visible: true

      property bool popupVisible: combo.popup.visible
      property real popupHeight: combo.popup.height

      function openPopup() {
        combo.popup.open()
      }

      ComboBox {
        id: combo
        model: ["item1", "item2", "item3"]
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "openPopup", Qt::DirectConnection));
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  EXPECT_TRUE(object->property("popupVisible").toBool());
  EXPECT_GT(object->property("popupHeight").toReal(), 0.0);
}

TEST_F(QmlSmoke, Controls_IconComboBoxPopupUsesSemanticDelegateHeight) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    Window {
      width: 360
      height: 700
      visible: true

      property var compact: compact
      property var large: large

      HnIconComboBox {
        id: compact
        model: 20
        sizeRole: HnControlSize.Compact
      }
      HnIconComboBox {
        id: large
        x: 160
        model: 20
        sizeRole: HnControlSize.Large
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> window{comp.create()};
  ASSERT_NE(window, nullptr);

  auto popupListHeight = [&](const char* comboProperty) {
    auto* combo = window->property(comboProperty).value<QObject*>();
    EXPECT_NE(combo, nullptr);
    auto* popup = combo->property("popup").value<QObject*>();
    EXPECT_NE(popup, nullptr);
    QMetaObject::invokeMethod(popup, "open", Qt::DirectConnection);
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    auto* list = popup->property("contentItem").value<QObject*>();
    EXPECT_NE(list, nullptr);
    const qreal height = list->property("height").toReal();
    QMetaObject::invokeMethod(popup, "close", Qt::DirectConnection);
    return height;
  };

  EXPECT_NEAR(popupListHeight("compact"), 8.0 * 28.0, 0.5);
  EXPECT_NEAR(popupListHeight("large"), 8.0 * 40.0, 0.5);
}

TEST_F(QmlSmoke, Menu_LoadsWithoutError) { checkComponent(engine_, R"(import Holonight; Menu {})"); }

TEST_F(QmlSmoke, Menu_InstantiatesAndOpens) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Menu {
      MenuItem { text: "Item 1" }
      MenuItem { text: "Item 2" }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  object->setProperty("opened", true);
}

TEST_F(QmlSmoke, MenuItemTracksHoverAndOpensSubmenuOnHover) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Window {
      width: 400
      height: 300
      visible: true
      property var menu: menu
      property var subMenu: subMenu
      function openMenu() { menu.popup(20, 20) }
      function submenuDelegateCenter() {
        const delegate = menu.contentItem.itemAtIndex(1)
        return delegate ? delegate.mapToItem(contentItem, delegate.width / 2, delegate.height / 2) : Qt.point(-1, -1)
      }
      function submenuDelegateObject() { return menu.contentItem.itemAtIndex(1) }
      Menu {
        id: menu
        MenuItem { text: "Plain" }
        Menu {
          id: subMenu
          title: "Submenu"
          MenuItem { text: "Nested" }
        }
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  auto* window = qobject_cast<QQuickWindow*>(object.get());
  ASSERT_NE(window, nullptr);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "openMenu", Qt::DirectConnection));
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

  QVariant center_value;
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "submenuDelegateCenter", Qt::DirectConnection,
                                        Q_RETURN_ARG(QVariant, center_value)));
  const QPointF center = center_value.toPointF();
  ASSERT_GE(center.x(), 0);
  ASSERT_GE(center.y(), 0);
  QTest::mouseMove(window, center.toPoint());

  QVariant delegate_value;
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "submenuDelegateObject", Qt::DirectConnection,
                                        Q_RETURN_ARG(QVariant, delegate_value)));
  auto* delegate = delegate_value.value<QObject*>();
  ASSERT_NE(delegate, nullptr);
  EXPECT_TRUE(delegate->property("hoverEnabled").toBool());
  QTRY_VERIFY_WITH_TIMEOUT(delegate->property("hovered").toBool(), 500);
  auto* submenu = object->property("subMenu").value<QObject*>();
  ASSERT_NE(submenu, nullptr);
  QTRY_VERIFY_WITH_TIMEOUT(submenu->property("visible").toBool(), 1000);
}

class ComboBoxGeometry : public QmlSmoke, public testing::WithParamInterface<QString> {};
INSTANTIATE_TEST_SUITE_P(Variants, ComboBoxGeometry,
                         testing::Values(QStringLiteral("H.ComboBox"), QStringLiteral("HnIconComboBox")));

TEST_P(ComboBoxGeometry, ScaledPopupMatchesControlSceneGeometry) {
  for (const qreal scale : {0.78, 1.0, 1.25}) {
    for (const bool rightEdge : {false, true}) {
      for (const bool opensAbove : {false, true}) {
        const qreal wrapper_x = rightEdge ? 480 - ((19 + 160) * scale) - 11 : 11 - (19 * scale);
        const qreal wrapper_y = opensAbove ? 335 - (23 * scale) : 41;
        QQmlComponent comp = QQmlComponent{&engine_};
        comp.setData(QString{R"(
          import QtQuick
          import QtQuick.Controls
          import Holonight as H
          import Holonight.Controls
          Window {
            width: 480
            height: 400
            visible: true

            property var combo: combo
            property bool popupUsesOverlay: combo.popup.parent === Overlay.overlay

            function moveAndReopen() {
                combo.popup.close()
                combo.parent.x -= 2
                combo.parent.y += 3
                combo.popup.open()
            }
            function controlTopLeft() { return combo.mapToItem(contentItem, 0, 0) }
            function controlBottomRight() { return combo.mapToItem(contentItem, combo.width, combo.height) }
            function popupTopLeft() { return combo.popup.background.mapToItem(contentItem, 0, 0) }
            function popupBottomRight() {
              return combo.popup.background.mapToItem(contentItem,
                                                       combo.popup.background.width,
                                                       combo.popup.background.height)
            }

            Item {
              x: %WRAPPER_X%
              y: %WRAPPER_Y%
              scale: %SCALE%
              transformOrigin: Item.TopLeft

              %TYPE% {
                id: combo
                x: 19
                y: 23
                width: 160
                model: ["one", "two", "three"]
                Component.onCompleted: popup.open()
              }
            }
          }
        )"}
                         .replace(QStringLiteral("%TYPE%"), GetParam())
                         .replace(QStringLiteral("%SCALE%"), QString::number(scale, 'f', 2))
                         .replace(QStringLiteral("%WRAPPER_X%"), QString::number(wrapper_x, 'f', 3))
                         .replace(QStringLiteral("%WRAPPER_Y%"), QString::number(wrapper_y, 'f', 3))
                         .toUtf8(),
                     QUrl{});
        ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
        std::unique_ptr<QObject> window{comp.create()};
        ASSERT_NE(window, nullptr);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

        auto* combo = window->property("combo").value<QObject*>();
        ASSERT_NE(combo, nullptr);
        ASSERT_TRUE(combo->property("popup").value<QObject*>()->property("visible").toBool());
        EXPECT_TRUE(combo->property("popupTransformSupported").toBool());
        EXPECT_NEAR(combo->property("effectiveScale").toReal(), scale, 0.001);
        EXPECT_TRUE(window->property("popupUsesOverlay").toBool());

        const auto mappedPoint = [&](const char* method) {
          QVariant result;
          EXPECT_TRUE(
              QMetaObject::invokeMethod(window.get(), method, Qt::DirectConnection, Q_RETURN_ARG(QVariant, result)));
          return result.toPointF();
        };
        const QPointF control_top_left = mappedPoint("controlTopLeft");
        const QPointF control_bottom_right = mappedPoint("controlBottomRight");
        const QPointF popup_top_left = mappedPoint("popupTopLeft");
        const QPointF popup_bottom_right = mappedPoint("popupBottomRight");
        EXPECT_NEAR(popup_top_left.x(), control_top_left.x(), 0.5) << "scale " << scale;
        EXPECT_NEAR(popup_bottom_right.x(), control_bottom_right.x(), 0.5) << "scale " << scale;
        EXPECT_GT(popup_top_left.x(), 5.0) << "scale " << scale;
        EXPECT_LT(popup_bottom_right.x(), 475.0) << "scale " << scale;

        if (opensAbove) {
          EXPECT_TRUE(combo->property("popup").value<QObject*>()->property("opensAbove").toBool());
          EXPECT_NEAR(popup_bottom_right.y(), control_top_left.y() - (2 * scale), 0.5) << "scale " << scale;
        } else {
          EXPECT_FALSE(combo->property("popup").value<QObject*>()->property("opensAbove").toBool());
          EXPECT_NEAR(popup_top_left.y(), control_bottom_right.y() + (2 * scale), 0.5) << "scale " << scale;
        }
        ASSERT_TRUE(QMetaObject::invokeMethod(window.get(), "moveAndReopen"));
        QCoreApplication::processEvents();
        EXPECT_NEAR(mappedPoint("popupTopLeft").x(), mappedPoint("controlTopLeft").x(), 0.5);
        EXPECT_NEAR(mappedPoint("popupBottomRight").x(), mappedPoint("controlBottomRight").x(), 0.5);
        if (opensAbove) {
          EXPECT_NEAR(mappedPoint("popupBottomRight").y(), mappedPoint("controlTopLeft").y() - (2 * scale), 0.5);
        } else {
          EXPECT_NEAR(mappedPoint("popupTopLeft").y(), mappedPoint("controlBottomRight").y() + (2 * scale), 0.5);
        }
      }
    }
  }
}

TEST_P(ComboBoxGeometry, EmptyAndLongModelsKeepSelectedItemVisible) {
  for (const qreal scale : {0.78, 1.0, 1.25}) {
    QQmlComponent component(&engine_);
    component.setData(QString{R"(
import QtQuick
import Holonight as H
import Holonight.Controls
Window {
    width: 400; height: 500; visible: true
    property alias combo: combo
    Item {
        scale: %SCALE%; transformOrigin: Item.TopLeft
        %TYPE% { id: combo; width: 200; model: 0; maximumVisibleItems: 4 }
    }
})"}
                          .replace("%TYPE%", GetParam())
                          .replace("%SCALE%", QString::number(scale))
                          .toUtf8(),
                      QUrl());
    std::unique_ptr<QObject> root(component.create());
    ASSERT_NE(root, nullptr) << component.errorString().toStdString();
    auto* combo = root->property("combo").value<QObject*>();
    auto* popup = combo->property("popup").value<QObject*>();
    ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
    QCoreApplication::processEvents();
    auto* list = popup->property("contentItem").value<QObject*>();
    EXPECT_EQ(list->property("count").toInt(), 0);
    EXPECT_EQ(list->property("height").toReal(), 0);
    EXPECT_FALSE(list->property("interactive").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(popup, "close"));
    ASSERT_TRUE(combo->setProperty("model", 100));
    ASSERT_TRUE(combo->setProperty("currentIndex", 99));
    ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return list->property("currentIndex").toInt() == 99; }));
    QCoreApplication::processEvents();
    EXPECT_TRUE(list->property("interactive").toBool());
    EXPECT_NEAR(list->property("height").toReal(), 4 * combo->property("delegateHeight").toReal(), 0.5);
    auto* selected = list->property("currentItem").value<QQuickItem*>();
    ASSERT_NE(selected, nullptr);
    EXPECT_GE(selected->y(), list->property("contentY").toReal() - 0.5);
    EXPECT_LE(selected->y() + selected->height(),
              list->property("contentY").toReal() + list->property("height").toReal() + 0.5);
  }
}

TEST_P(ComboBoxGeometry, RefreshesPopupGeometryAfterAncestorLayout) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(QString{R"(
    import QtQuick
    import Holonight as H
    import Holonight.Controls
    Window {
      width: 480
      height: 400
      visible: true

      property var combo: combo
      function layoutAndOpen() {
        form.x = 245
        form.y = 306.25
        form.scale = 1.25
        combo.popup.open()
      }
      function controlTopLeft() { return combo.mapToItem(contentItem, 0, 0) }
      function popupTopLeft() { return combo.popup.background.mapToItem(contentItem, 0, 0) }

      Item {
        id: form
        transformOrigin: Item.TopLeft

        %TYPE% {
          id: combo
          x: 19
          y: 23
          width: 160
          model: ["one", "two", "three"]
        }
      }
    }
  )"}
                   .replace(QStringLiteral("%TYPE%"), GetParam())
                   .toUtf8(),
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> window{comp.create()};
  ASSERT_NE(window, nullptr);
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  ASSERT_TRUE(QMetaObject::invokeMethod(window.get(), "layoutAndOpen", Qt::DirectConnection));
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

  const auto mappedPoint = [&](const char* method) {
    QVariant result;
    EXPECT_TRUE(QMetaObject::invokeMethod(window.get(), method, Qt::DirectConnection, Q_RETURN_ARG(QVariant, result)));
    return result.toPointF();
  };
  auto* combo = window->property("combo").value<QObject*>();
  ASSERT_NE(combo, nullptr);
  auto* popup = combo->property("popup").value<QObject*>();
  ASSERT_NE(popup, nullptr);
  EXPECT_TRUE(popup->property("opensAbove").toBool());
  EXPECT_NEAR(combo->property("effectiveScale").toReal(), 1.25, 0.001);
  EXPECT_NEAR(mappedPoint("popupTopLeft").x(), mappedPoint("controlTopLeft").x(), 0.5);
  EXPECT_GT(mappedPoint("popupTopLeft").x(), 250.0);
  EXPECT_GT(mappedPoint("popupTopLeft").y(), 200.0);
}

TEST_P(ComboBoxGeometry, ReportsUnsupportedPopupTransforms) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(QString{R"(
    import QtQuick
    import Holonight as H
    import Holonight.Controls
    Item {
      property var nonUniform: nonUniform
      property var rotated: rotated
      Item {
        scale: 1.25
        transform: Scale { xScale: 1; yScale: 0.8 }
        %TYPE% { id: nonUniform }
      }
      Item {
        rotation: 5
        %TYPE% { id: rotated }
      }
    }
  )"}
                   .replace(QStringLiteral("%TYPE%"), GetParam())
                   .toUtf8(),
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_FALSE(object->property("nonUniform").value<QObject*>()->property("popupTransformSupported").toBool());
  EXPECT_FALSE(object->property("rotated").value<QObject*>()->property("popupTransformSupported").toBool());
}

TEST_P(ComboBoxGeometry, AllDelegateCornersFollowControlRadius) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(QString{R"(
    import QtQuick
    import Holonight as H
    import Holonight.Controls
    Window {
      width: 320
      height: 240
      visible: true
      property var combo: combo
      function openPopup() { combo.popup.open() }
      function delegateRadius(index, propertyName) {
        const delegate = combo.popup.contentItem.itemAtIndex(index)
        return delegate ? delegate.background[propertyName] : -1
      }
      %TYPE% { id: combo; model: ["first", "middle", "last"] }
    }
  )"}
                   .replace(QStringLiteral("%TYPE%"), GetParam())
                   .toUtf8(),
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "openPopup", Qt::DirectConnection));
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

  const auto radius = [&](int index, const char* property_name) {
    QVariant result;
    EXPECT_TRUE(QMetaObject::invokeMethod(object.get(), "delegateRadius", Qt::DirectConnection,
                                          Q_RETURN_ARG(QVariant, result), Q_ARG(QVariant, index),
                                          Q_ARG(QVariant, QString::fromLatin1(property_name))));
    return result.toReal();
  };
  const auto expected = radius(0, "semanticRadius");
  ASSERT_GT(expected, 0.0);
  for (int index = 0; index < 3; ++index) {
    for (const auto* corner : {"topLeftRadius", "topRightRadius", "bottomLeftRadius", "bottomRightRadius"}) {
      EXPECT_DOUBLE_EQ(radius(index, corner), expected);
    }
  }
}

TEST_P(ComboBoxGeometry, BoundsPopupByModelAndMaximumVisibleItems) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(QString{R"(
    import QtQuick
    import Holonight as H
    import Holonight.Controls
    Window {
      width: 400
      height: 600
      visible: true

      property var shortCombo: shortCombo
      property var defaultCombo: defaultCombo
      property var fourCombo: fourCombo
      property var invalidCombo: invalidCombo

      function openCombo(combo) {
        combo.popup.open()
      }

      %TYPE% { id: shortCombo; model: ["1", "2", "3"] }
      %TYPE% { id: defaultCombo; x: 130; model: 20 }
      %TYPE% { id: fourCombo; x: 260; model: 20; maximumVisibleItems: 4 }
      %TYPE% { id: invalidCombo; y: 320; model: 20; maximumVisibleItems: -5 }
    }
  )"}
                   .replace(QStringLiteral("%TYPE%"), GetParam())
                   .toUtf8(),
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> window{comp.create()};
  ASSERT_NE(window, nullptr);

  auto verifyPopup = [&](const char* comboProperty, qreal expectedRows) {
    auto* combo = window->property(comboProperty).value<QObject*>();
    ASSERT_NE(combo, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(window.get(), "openCombo", Qt::DirectConnection,
                                          Q_ARG(QVariant, QVariant::fromValue(combo))));
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    auto* popup = combo->property("popup").value<QObject*>();
    ASSERT_NE(popup, nullptr);
    auto* list = popup->property("contentItem").value<QObject*>();
    ASSERT_NE(list, nullptr);
    EXPECT_NEAR(list->property("height").toReal(), expectedRows * combo->property("delegateHeight").toReal(), 0.5);
    EXPECT_NEAR(popup->property("height").toReal(), (expectedRows * combo->property("delegateHeight").toReal()) + 8.0,
                0.5);
    popup->setProperty("visible", false);
  };

  verifyPopup("shortCombo", 3);
  verifyPopup("defaultCombo", 8);
  verifyPopup("fourCombo", 4);
  verifyPopup("invalidCombo", 1);
  EXPECT_EQ(window->property("invalidCombo").value<QObject*>()->property("resolvedMaximumVisibleItems").toInt(), 1);
}

TEST_P(ComboBoxGeometry, ConstrainsPopupToWindowAndKeepsOverflowInteractive) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(QString{R"(
    import QtQuick
    import Holonight as H
    import Holonight.Controls
    Window {
      width: 240
      height: 120
      visible: true

      property var combo: combo

      function navigateToLast() {
        navigationTimer.start()
      }

      Timer {
        id: navigationTimer
        interval: 1
        repeat: true
        onTriggered: {
          if (combo.highlightedIndex < combo.count - 1)
            combo.incrementCurrentIndex()
          else
            stop()
        }
      }

      %TYPE% {
        id: combo
        y: 72
        model: 20
        Component.onCompleted: popup.open()
      }
    }
  )"}
                   .replace(QStringLiteral("%TYPE%"), GetParam())
                   .toUtf8(),
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> window{comp.create()};
  ASSERT_NE(window, nullptr);
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

  auto* combo = window->property("combo").value<QObject*>();
  ASSERT_NE(combo, nullptr);
  auto* popup = combo->property("popup").value<QObject*>();
  ASSERT_NE(popup, nullptr);
  auto* list = popup->property("contentItem").value<QObject*>();
  ASSERT_NE(list, nullptr);

  EXPECT_LE(popup->property("height").toReal(), popup->property("availableVerticalSpace").toReal() + 0.5);
  EXPECT_TRUE(popup->property("opensAbove").toBool());
  EXPECT_GT(list->property("contentHeight").toReal(), list->property("height").toReal());
  EXPECT_TRUE(list->property("interactive").toBool());

  ASSERT_TRUE(QMetaObject::invokeMethod(window.get(), "navigateToLast", Qt::DirectConnection));
  EXPECT_TRUE(waitForPropertyInt(list, "currentIndex", 19));
  EXPECT_GT(list->property("contentY").toReal(), 0.0);
}
