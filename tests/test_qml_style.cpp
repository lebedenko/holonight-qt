// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "qml_smoke_support.h"

using namespace SmokeSupport;

TEST_F(QmlSmoke, Button_LoadsWithoutError) { checkComponent(engine_, R"(import Holonight; Button { text: "test" })"); }

TEST_F(QmlSmoke, Button_UsesSemanticIconSizeAndIconOnlyPadding) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import QtQuick.Controls
    import Holonight
    Item {
      property alias textButton: textButton
      property alias textAndIconButton: textAndIconButton
      property alias iconOnlyButton: iconOnlyButton
      property int textAndIconWidth: textAndIconButton.icon.width
      property int textAndIconHeight: textAndIconButton.icon.height
      property int iconOnlyWidth: iconOnlyButton.icon.width
      property int iconOnlyHeight: iconOnlyButton.icon.height

      Button {
        id: textButton
        font.pixelSize: 12
        text: "Text"
      }
      Button {
        id: textAndIconButton
        font.pixelSize: 12
        text: "Text and icon"
        icon.source: "missing-test-icon.svg"
      }
      Button {
        id: iconOnlyButton
        font.pixelSize: 12
        implicitWidth: implicitHeight
        display: AbstractButton.IconOnly
        icon.source: "missing-test-icon.svg"
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* text_button = root->property("textButton").value<QObject*>();
  auto* text_and_icon_button = root->property("textAndIconButton").value<QObject*>();
  auto* icon_only_button = root->property("iconOnlyButton").value<QObject*>();
  ASSERT_NE(text_button, nullptr);
  ASSERT_NE(text_and_icon_button, nullptr);
  ASSERT_NE(icon_only_button, nullptr);

  EXPECT_EQ(text_button->property("implicitHeight").toInt(), 32);
  EXPECT_EQ(text_and_icon_button->property("implicitHeight").toInt(), 32);
  EXPECT_EQ(icon_only_button->property("implicitHeight").toInt(), 32);
  EXPECT_EQ(icon_only_button->property("implicitWidth").toInt(), 32);

  EXPECT_EQ(text_button->property("leftPadding").toInt(), 12);
  EXPECT_EQ(text_button->property("rightPadding").toInt(), 12);
  EXPECT_EQ(text_and_icon_button->property("leftPadding").toInt(), 12);
  EXPECT_EQ(text_and_icon_button->property("rightPadding").toInt(), 12);
  EXPECT_EQ(icon_only_button->property("leftPadding").toInt(), 8);
  EXPECT_EQ(icon_only_button->property("rightPadding").toInt(), 8);
  EXPECT_GE(icon_only_button->property("availableWidth").toInt(), 16);

  EXPECT_EQ(root->property("textAndIconWidth").toInt(), 16);
  EXPECT_EQ(root->property("textAndIconHeight").toInt(), 16);
  EXPECT_EQ(root->property("iconOnlyWidth").toInt(), 16);
  EXPECT_EQ(root->property("iconOnlyHeight").toInt(), 16);
}

TEST_F(QmlSmoke, Button_HoverEnabledAndStateColors) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Item {
      property alias defaultBtn: defaultBtn
      property alias defaultPressedBtn: defaultPressedBtn
      property alias primaryBtn: primaryBtn
      property alias primaryPressedBtn: primaryPressedBtn
      property alias disabledBtn: disabledBtn

      property color defaultIconColor: defaultBtn.icon.color
      property color primaryIconColor: primaryBtn.icon.color
      property color disabledIconColor: disabledBtn.icon.color

      Button { id: defaultBtn; text: "Default" }
      Button { id: defaultPressedBtn; text: "Default Pressed"; down: true }
      Button { id: primaryBtn; text: "Primary"; highlighted: true }
      Button { id: primaryPressedBtn; text: "Primary Pressed"; highlighted: true; down: true }
      Button { id: disabledBtn; text: "Disabled"; enabled: false }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* defaultBtn = root->property("defaultBtn").value<QObject*>();
  auto* defaultPressedBtn = root->property("defaultPressedBtn").value<QObject*>();

  auto* primaryBtn = root->property("primaryBtn").value<QObject*>();
  auto* primaryPressedBtn = root->property("primaryPressedBtn").value<QObject*>();

  ASSERT_NE(defaultBtn, nullptr);
  ASSERT_NE(primaryBtn, nullptr);

  EXPECT_TRUE(defaultBtn->property("hoverEnabled").toBool());
  EXPECT_TRUE(primaryBtn->property("hoverEnabled").toBool());

  const Holonight::ColorTokens tok = canonicalDefaultTokens();

  // Default button colors
  EXPECT_EQ(defaultBtn->property("background").value<QObject*>()->property("color").value<QColor>(), tok.surfaceRaised);
  EXPECT_EQ(defaultPressedBtn->property("background").value<QObject*>()->property("color").value<QColor>(),
            Holonight::detail::interactionFill(tok.surfaceRaised, tok.textPrimary, true));

  // Primary button colors
  EXPECT_EQ(primaryBtn->property("background").value<QObject*>()->property("color").value<QColor>(), tok.primary);
  EXPECT_EQ(primaryPressedBtn->property("background").value<QObject*>()->property("color").value<QColor>(),
            tok.primaryPressed);

  // Button icons follow the same foreground colors as their labels.
  EXPECT_EQ(root->property("defaultIconColor").value<QColor>(), tok.textPrimary);
  EXPECT_EQ(root->property("primaryIconColor").value<QColor>(), tok.onPrimary);
  EXPECT_EQ(root->property("disabledIconColor").value<QColor>(), tok.textDisabled);
}

TEST_F(QmlSmoke, StyleModule_DoesNotExportSharedTypes) {
  for (const char* qml : {
           R"(import Holonight; HnIcon {})",
           R"(import Holonight; HnSurfaceFrame {})",
           R"(import Holonight; HnApplicationWindow {})",
       }) {
    QQmlComponent comp = QQmlComponent{&engine_};
    comp.setData(qml, QUrl{});
    EXPECT_EQ(comp.status(), QQmlComponent::Error);
  }
}

TEST_F(QmlSmoke, ScrollBar_LoadsWithoutError) { checkComponent(engine_, R"(import Holonight; ScrollBar {})"); }

TEST_F(QmlSmoke, ScrollBar_HoverEnabledAndOrientations) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Item {
      property alias vBar: vBar
      property alias hBar: hBar

      ScrollBar { id: vBar; orientation: Qt.Vertical; active: true }
      ScrollBar { id: hBar; orientation: Qt.Horizontal; active: true }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* vBar = root->property("vBar").value<QObject*>();
  auto* hBar = root->property("hBar").value<QObject*>();
  ASSERT_NE(vBar, nullptr);
  ASSERT_NE(hBar, nullptr);

  EXPECT_TRUE(vBar->property("hoverEnabled").toBool());
  EXPECT_TRUE(hBar->property("hoverEnabled").toBool());
}

TEST_F(QmlSmoke, ItemDelegate_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; ItemDelegate { text: "Item" })");
}

TEST_F(QmlSmoke, ItemDelegate_SelectionAndStateColors) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Item {
      property alias normalDelegate: normalDelegate
      property alias highlightedDelegate: highlightedDelegate
      property alias pressedDelegate: pressedDelegate

      ItemDelegate { id: normalDelegate; text: "Normal" }
      ItemDelegate { id: highlightedDelegate; text: "Highlighted"; highlighted: true }
      ItemDelegate { id: pressedDelegate; text: "Pressed"; down: true }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* normalDelegate = root->property("normalDelegate").value<QObject*>();
  auto* highlightedDelegate = root->property("highlightedDelegate").value<QObject*>();
  auto* pressedDelegate = root->property("pressedDelegate").value<QObject*>();

  ASSERT_NE(normalDelegate, nullptr);
  ASSERT_NE(highlightedDelegate, nullptr);
  ASSERT_NE(pressedDelegate, nullptr);

  const Holonight::ColorTokens tok = canonicalDefaultTokens();

  // Committed selection owns both the fill and label.
  auto* highlightedBase = highlightedDelegate->findChild<QObject*>(QStringLiteral("hnItemDelegateBase"));
  auto* highlightedSelection =
      highlightedDelegate->findChild<QObject*>(QStringLiteral("hnItemDelegateSelectedOverlay"));
  ASSERT_NE(highlightedBase, nullptr);
  ASSERT_NE(highlightedSelection, nullptr);
  EXPECT_EQ(highlightedBase->property("color").value<QColor>(), QColor{Qt::transparent});
  EXPECT_EQ(highlightedSelection->property("color").value<QColor>(), tok.surfaceSelected);
  EXPECT_TRUE(highlightedSelection->property("visible").toBool());
  auto* label = highlightedDelegate->findChild<QObject*>(QStringLiteral("hnItemDelegateLabel"));
  ASSERT_NE(label, nullptr);
  EXPECT_EQ(label->property("color").value<QColor>(), tok.textPrimary);

  // Pressed item delegates use the same opaque resolved surface as segmented controls.
  auto* pressedBase = pressedDelegate->findChild<QObject*>(QStringLiteral("hnItemDelegateBase"));
  ASSERT_NE(pressedBase, nullptr);
  EXPECT_EQ(pressedBase->property("color").value<QColor>(), tok.surfaceElevated);
}

TEST_F(QmlSmoke, ScrollView_LoadsWithoutError) {
  checkComponent(engine_, R"(import QtQuick; import Holonight; ScrollView { Item { width: 100; height: 500 } } )");
}

TEST_F(QmlSmoke, TextField_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; TextField { placeholderText: "hint" })");
}

TEST_F(QmlSmoke, TextField_ImplicitWidthIncludesLongPlaceholder) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import Holonight
    TextField { placeholderText: "A placeholder that is substantially wider than the default background width" }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_GT(object->property("implicitWidth").toReal(), 200.0);
}

TEST_F(QmlSmoke, TextArea_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; TextArea { placeholderText: "hint" })");
}

TEST_F(QmlSmoke, SpinBox_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; SpinBox { value: 42; from: 0; to: 100 })");
}

TEST_F(QmlSmoke, CheckBoxKeyboardFocusFollowsIndicatorRadius) {
  QQmlComponent component{&engine_};
  component.setData(R"(
    import QtQuick
    import Holonight as H
    Window {
      visible: true
      width: 200; height: 80
      H.CheckBox { objectName: "checkbox"; x: 20; y: 20; text: "Focused" }
    }
  )",
                    QUrl{});
  ASSERT_EQ(component.status(), QQmlComponent::Ready) << component.errorString().toStdString();
  std::unique_ptr<QObject> root{component.create()};
  ASSERT_NE(root, nullptr);
  auto* checkbox = root->findChild<QQuickItem*>("checkbox");
  ASSERT_NE(checkbox, nullptr);
  checkbox->forceActiveFocus(Qt::TabFocusReason);
  QCoreApplication::processEvents();
  auto* indicator = checkbox->property("indicator").value<QQuickItem*>();
  ASSERT_NE(indicator, nullptr);
  EXPECT_DOUBLE_EQ(indicator->property("radius").toDouble(), 3.0);
  QQuickItem* ring = nullptr;
  for (auto* child : indicator->childItems()) {
    if (child->width() == indicator->width() + 4) {
      ring = child;
    }
  }
  ASSERT_NE(ring, nullptr);
  EXPECT_DOUBLE_EQ(ring->property("radius").toDouble(), 5.0);
  EXPECT_TRUE(ring->isVisible());
}

TEST_F(QmlSmoke, CheckBox_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; CheckBox { text: "check" })");
}

TEST_F(QmlSmoke, RadioButton_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; RadioButton { text: "option" })");
}

TEST_F(QmlSmoke, ComboBox_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; ComboBox { model: ["a", "b"] })");
}

TEST_F(QmlSmoke, Slider_LoadsWithoutError) { checkComponent(engine_, R"(import Holonight; Slider {})"); }

TEST_F(QmlSmoke, Switch_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; Switch { text: "toggle" })");
}

// Keep the exhaustive geometry matrix in a single test scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_F(QmlSmoke, Indicators_ReserveLayoutSpaceAndMirror) {
  for (const auto* type : {"CheckBox", "RadioButton", "Switch"}) {
    for (bool mirrored : {false, true}) {
      for (bool labeled : {false, true}) {
        for (int size_role : {0, 1, 2, 3}) {
          SCOPED_TRACE(::testing::Message()
                       << type << " mirrored=" << mirrored << " labeled=" << labeled << " size=" << size_role);
          const auto qml =
              QStringLiteral(R"(
            import QtQuick
            import QtQuick.Layouts
            import Holonight as H
            Item {
              width: 400
              height: 100
              RowLayout {
                anchors.fill: parent
                layoutDirection: %1 ? Qt.RightToLeft : Qt.LeftToRight
                Text { objectName: "label"; text: "Adjacent label"; Layout.fillWidth: true }
                H.%2 {
                  objectName: "control"
                  LayoutMirroring.enabled: %1
                  %3
                  %4
                }
              }
            }
          )")
                  .arg(mirrored ? "true" : "false", type,
                       labeled ? "text: \"Labeled control\"" : "contentItem: null; padding: 0; spacing: 0",
                       QString::fromLatin1(type) == "Switch" ? QStringLiteral("sizeRole: %1").arg(size_role) : "");
          QQmlComponent comp{&engine_};
          comp.setData(qml.toUtf8(), QUrl{});
          ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
          std::unique_ptr<QObject> root{comp.create()};
          ASSERT_NE(root, nullptr);
          QCoreApplication::processEvents();
          auto* control = root->findChild<QQuickItem*>(QStringLiteral("control"));
          auto* label = root->findChild<QQuickItem*>(QStringLiteral("label"));
          ASSERT_NE(control, nullptr);
          ASSERT_NE(label, nullptr);
          auto* indicator = control->property("indicator").value<QQuickItem*>();
          ASSERT_NE(indicator, nullptr);
          for (bool enabled : {true, false}) {
            for (bool checked : {false, true}) {
              control->setProperty("enabled", enabled);
              control->setProperty("checked", checked);
              QCoreApplication::processEvents();
              EXPECT_GE(control->implicitWidth(), indicator->width());
              EXPECT_GE(control->implicitHeight(), indicator->height());
              EXPECT_GE(indicator->x(), 0);
              EXPECT_LE(indicator->x() + indicator->width(), control->width());
              EXPECT_GE(indicator->y(), 0);
              EXPECT_LE(indicator->y() + indicator->height(), control->height());
              if (mirrored) {
                EXPECT_LE(control->x() + control->width(), label->x());
                EXPECT_NEAR(indicator->x() + indicator->width(),
                            control->width() - control->property("rightPadding").toDouble(), 0.001);
              } else {
                EXPECT_GE(control->x(), label->x() + label->width());
                EXPECT_NEAR(indicator->x(), control->property("leftPadding").toDouble(), 0.001);
              }
              EXPECT_LE(control->x() + indicator->x() + indicator->width(), 400);
              if (labeled) {
                auto* content = control->property("contentItem").value<QQuickItem*>();
                ASSERT_NE(content, nullptr);
                EXPECT_GE(content->property(mirrored ? "rightPadding" : "leftPadding").toDouble(), indicator->width());
              }
            }
          }
        }
      }
    }
  }
}

TEST_F(QmlSmoke, Switch_KnobRemainsVisibleAcrossThemesAndHoverStates) {
  EnvGuard config_guard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  for (const auto* scheme : {
           "holonight-dark",
           "holonight-light",
           "holonight-mocha",
           "holonight-latte",
           "holonight-storm",
           "holonight-day",
           "holonight-ember",
           "holonight-sol",
           "holonight-cyber-d",
           "holonight-cyber-l",
           "holonight-dracula",
           "holonight-alucard",
           "holonight-frost",
           "holonight-snow",
           "holonight-canopy",
           "holonight-glade",
       }) {
    SCOPED_TRACE(scheme);
    const auto path = dir.filePath(QString::fromLatin1(scheme) + ".toml");
    qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());
    writeAppearance(path, scheme);
    QQmlEngine engine;
    engine.addImportPath(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)));
    QQmlComponent comp{&engine};
    comp.setData(R"(
      import QtQuick
      import Holonight
      Window {
        width: 200
        height: 100
        visible: true
        property alias toggle: toggle
        property color knobColor: toggle.checked ? toggle.controlColors.colors.onPrimary
                                                 : toggle.controlColors.colors.textPrimary
        property color trackColor: toggle.checked
          ? (toggle.hovered ? toggle.controlColors.colors.primaryHover : toggle.controlColors.colors.primary)
          : (toggle.hovered ? toggle.controlColors.colors.textMuted : toggle.controlColors.colors.borderPassive)
        property color disabledKnobColor: toggle.controlColors.colors.disabledThumb
        property color disabledTrackColor: toggle.controlColors.colors.surface
        Switch { id: toggle; x: 40; y: 30; hoverEnabled: true }
      }
    )",
                 QUrl{});
    ASSERT_TRUE(comp.isReady()) << comp.errorString().toStdString();
    std::unique_ptr<QObject> object{comp.create()};
    ASSERT_NE(object, nullptr);
    auto* window = qobject_cast<QQuickWindow*>(object.get());
    ASSERT_NE(window, nullptr);
    ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
    auto* toggle = object->property("toggle").value<QQuickItem*>();
    ASSERT_NE(toggle, nullptr);
    auto* indicator = toggle->property("indicator").value<QQuickItem*>();
    ASSERT_NE(indicator, nullptr);
    const auto children = indicator->childItems();
    ASSERT_EQ(children.size(), 3);
    auto* track = children.front();
    auto* knob = children.back();
    const QPoint center = toggle->mapToScene(QPointF{toggle->width() / 2, toggle->height() / 2}).toPoint();

    for (const bool checked : {false, true}) {
      ASSERT_TRUE(toggle->setProperty("checked", checked));
      for (const bool hovered : {false, true, false}) {
        SCOPED_TRACE(checked ? "checked" : "unchecked");
        SCOPED_TRACE(hovered ? "hovered" : "idle");
        QTest::mouseMove(window, hovered ? center : QPoint{1, 1});
        ASSERT_TRUE(QTest::qWaitFor([&] { return toggle->property("hovered").toBool() == hovered; }));
        ASSERT_TRUE(waitForPropertyColor(track, "color", object->property("trackColor").value<QColor>()));
        ASSERT_TRUE(waitForPropertyColor(knob, "color", object->property("knobColor").value<QColor>()));
        EXPECT_NE(knob->property("color").value<QColor>(), track->property("color").value<QColor>());
      }
    }
    ASSERT_TRUE(toggle->setProperty("enabled", false));
    for (const bool checked : {false, true}) {
      ASSERT_TRUE(toggle->setProperty("checked", checked));
      ASSERT_TRUE(waitForPropertyColor(track, "color", object->property("disabledTrackColor").value<QColor>()));
      ASSERT_TRUE(waitForPropertyColor(knob, "color", object->property("disabledKnobColor").value<QColor>()));
    }
  }
}

TEST_F(QmlSmoke, Switch_SizeRoles) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    import Holonight.Core

    Item {
      property alias xs: xs
      property alias compact: compact
      property alias normal: normal
      property alias large: large
      property alias hero: hero
      property alias invalid: invalid

      Switch { id: xs; sizeRole: HnControlSize.Xs }
      Switch { id: compact; sizeRole: HnControlSize.Compact }
      Switch { id: normal }
      Switch { id: large; sizeRole: HnControlSize.Large }
      Switch { id: hero; sizeRole: HnControlSize.Hero }
      Switch { id: invalid; sizeRole: 999 }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* compact = root->property("compact").value<QObject*>();
  auto* extra_small = root->property("xs").value<QObject*>();
  auto* normal = root->property("normal").value<QObject*>();
  auto* large = root->property("large").value<QObject*>();
  auto* hero = root->property("hero").value<QObject*>();
  auto* invalid = root->property("invalid").value<QObject*>();

  ASSERT_NE(compact, nullptr);
  ASSERT_NE(extra_small, nullptr);
  ASSERT_NE(normal, nullptr);
  ASSERT_NE(large, nullptr);
  ASSERT_NE(hero, nullptr);
  ASSERT_NE(invalid, nullptr);

  EXPECT_EQ(compact->property("resolvedSizeRole").toInt(), 0);
  EXPECT_EQ(extra_small->property("resolvedSizeRole").toInt(), 4);
  EXPECT_EQ(extra_small->property("indicatorTrackWidth").toDouble(), 24.0);
  EXPECT_EQ(extra_small->property("indicatorTrackHeight").toDouble(), 12.0);
  EXPECT_EQ(extra_small->property("indicatorThumbSize").toDouble(), 8.0);
  EXPECT_EQ(normal->property("resolvedSizeRole").toInt(), 1);
  EXPECT_EQ(large->property("resolvedSizeRole").toInt(), 2);
  EXPECT_EQ(hero->property("resolvedSizeRole").toInt(), 3);
  EXPECT_EQ(invalid->property("resolvedSizeRole").toInt(), 1);

  EXPECT_EQ(compact->property("indicatorTrackWidth").toDouble(), 28.0);
  EXPECT_EQ(normal->property("indicatorTrackWidth").toDouble(), 34.0);
  EXPECT_EQ(large->property("indicatorTrackWidth").toDouble(), 44.0);
  EXPECT_EQ(hero->property("indicatorTrackWidth").toDouble(), 56.0);

  EXPECT_EQ(compact->property("indicatorTrackHeight").toDouble(), 14.0);
  EXPECT_EQ(normal->property("indicatorTrackHeight").toDouble(), 16.0);
  EXPECT_EQ(large->property("indicatorTrackHeight").toDouble(), 22.0);
  EXPECT_EQ(hero->property("indicatorTrackHeight").toDouble(), 28.0);

  EXPECT_EQ(compact->property("indicatorThumbSize").toDouble(), 10.0);
  EXPECT_EQ(normal->property("indicatorThumbSize").toDouble(), 12.0);
  EXPECT_EQ(large->property("indicatorThumbSize").toDouble(), 16.0);
  EXPECT_EQ(hero->property("indicatorThumbSize").toDouble(), 22.0);
}

TEST_F(QmlSmoke, ProgressBar_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; ProgressBar { value: 0.5 })");
}

TEST_F(QmlSmoke, ProgressBar_IndeterminateAnimationFollowsEffectiveVisibility) {
  QQmlComponent comp{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    Window {
      visible: true
      width: 240
      height: 40
      Item {
        objectName: "container"
        anchors.fill: parent
        ProgressBar {
          objectName: "progress"
          indeterminate: true
        }
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> window{comp.create()};
  ASSERT_NE(window, nullptr);
  auto* container = window->findChild<QObject*>(QStringLiteral("container"));
  ASSERT_NE(container, nullptr);
  auto* progress = container->findChild<QObject*>(QStringLiteral("progress"));
  ASSERT_NE(progress, nullptr);
  auto* animation = progress->findChild<QObject*>(QStringLiteral("hnProgressBarIndeterminateAnimation"));
  ASSERT_NE(animation, nullptr);
  auto* indicator = progress->findChild<QObject*>(QStringLiteral("hnProgressBarIndicator"));
  ASSERT_NE(indicator, nullptr);
  const auto running = [&] { return animation->property("running").toBool(); };
  const auto wait_for_motion = [&] {
    const qreal initial_width = indicator->property("width").toReal();
    return QTest::qWaitFor([&] { return running() && indicator->property("width").toReal() != initial_width; });
  };

  ASSERT_TRUE(wait_for_motion());
  ASSERT_TRUE(progress->setProperty("visible", false));
  EXPECT_FALSE(running());
  ASSERT_TRUE(progress->setProperty("visible", true));
  ASSERT_TRUE(wait_for_motion());
  ASSERT_TRUE(container->setProperty("visible", false));
  EXPECT_FALSE(running());
  ASSERT_TRUE(container->setProperty("visible", true));
  ASSERT_TRUE(wait_for_motion());
  ASSERT_TRUE(progress->setProperty("indeterminate", false));
  EXPECT_FALSE(running());
}

TEST_F(QmlSmoke, ProgressBar_IndeterminateIndicatorEntersTravelsAndExitsTrack) {
  QQmlComponent comp{&engine_};
  comp.setData(R"(
    import Holonight
    ProgressBar {
      width: 200
      indeterminate: true
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> progress{comp.create()};
  ASSERT_NE(progress, nullptr);

  auto* track = progress->property("contentItem").value<QObject*>();
  auto* indicator = progress->findChild<QObject*>(QStringLiteral("hnProgressBarIndicator"));
  ASSERT_NE(track, nullptr);
  ASSERT_NE(indicator, nullptr);

  const auto left = [&] { return indicator->property("x").toReal(); };
  const auto width = [&] { return indicator->property("width").toReal(); };
  const auto track_width = [&] { return track->property("width").toReal(); };
  const auto right = [&] { return left() + width(); };

  ASSERT_TRUE(QTest::qWaitFor([&] { return left() == 0.0 && width() > 0.0 && width() < 0.3 * track_width(); }));
  ASSERT_TRUE(QTest::qWaitFor([&] { return left() > 0.0 && right() < track_width() - 1.0; }));
  EXPECT_NEAR(width(), 0.3 * track_width(), 0.001);

  const qreal previous_track_width = track_width();
  const qreal previous_x = left();
  ASSERT_TRUE(progress->setProperty("width", 320));
  ASSERT_GT(track_width(), previous_track_width);
  EXPECT_NEAR(left(), previous_x * track_width() / previous_track_width, 0.001);
  EXPECT_NEAR(width(), 0.3 * track_width(), 0.001);

  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return left() > (0.7 * track_width()) + 1.0 && width() > 1.0 && width() < 0.3 * track_width(); }));
  EXPECT_NEAR(right(), track_width(), 0.001);
}

TEST_F(QmlSmoke, TabBar_LoadsWithoutError) { checkComponent(engine_, R"(import Holonight; TabBar {})"); }

TEST_F(QmlSmoke, TabButton_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; TabButton { text: "Tab 1" })");
}

TEST_F(QmlSmoke, MenuItem_LoadsWithoutError) {
  checkComponent(engine_, R"(import Holonight; MenuItem { text: "Action" })");
}

TEST_F(QmlSmoke, MenuItem_RendersStandardIconAndIndependentCheckmark) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight
    import Holonight.Core
    Item {
      property real expectedMenuRadius: HnAppearance.roundedRadius(HnSurfaceRole.Menu, highlighted.width,
                                                                   highlighted.height, HnAppearance.revision)
      property alias plain: plain
      property alias checkedIcon: checkedIcon
      property alias highlighted: highlighted
      property alias pressedHighlighted: pressedHighlighted
      MenuItem { id: plain; text: "Plain" }
      MenuItem {
        id: checkedIcon
        text: "Open folder"
        checkable: true
        checked: true
        icon.source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"
      }
      MenuItem {
        id: highlighted
        text: "Highlighted"
        highlighted: true
        icon.source: "qrc:/qt/qml/Holonight/Controls/assets/edit.svg"
      }
      MenuItem {
        id: pressedHighlighted
        text: "Pressed"
        highlighted: true
        down: true
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);

  auto* plain = root->property("plain").value<QObject*>();
  auto* checked_icon = root->property("checkedIcon").value<QObject*>();
  auto* highlighted = root->property("highlighted").value<QObject*>();
  auto* pressed_highlighted = root->property("pressedHighlighted").value<QObject*>();
  ASSERT_NE(plain, nullptr);
  ASSERT_NE(checked_icon, nullptr);
  ASSERT_NE(highlighted, nullptr);
  ASSERT_NE(pressed_highlighted, nullptr);

  auto* icon = checked_icon->findChild<QObject*>(QStringLiteral("hnMenuItemIcon"));
  ASSERT_NE(icon, nullptr);
  EXPECT_TRUE(icon->property("visible").toBool());
  EXPECT_DOUBLE_EQ(icon->property("size").toReal(), 16.0);
  EXPECT_FALSE(plain->findChild<QObject*>(QStringLiteral("hnMenuItemIcon"))->property("visible").toBool());

  const Holonight::ColorTokens tok = canonicalDefaultTokens();
  EXPECT_EQ(highlighted->property("background").value<QObject*>()->property("color").value<QColor>(), tok.primary);
  EXPECT_EQ(pressed_highlighted->property("background").value<QObject*>()->property("color").value<QColor>(),
            tok.primaryPressed);
  EXPECT_EQ(highlighted->findChild<QObject*>(QStringLiteral("hnMenuItemLabel"))->property("color").value<QColor>(),
            tok.onPrimary);
  EXPECT_DOUBLE_EQ(highlighted->property("background").value<QObject*>()->property("semanticRadius").toReal(),
                   root->property("expectedMenuRadius").toReal());
}

TEST_F(QmlSmoke, ToolTip_LoadsWithoutError) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import Holonight
    ToolTip { text: "hint" }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> tooltip{comp.create()};
  ASSERT_NE(tooltip, nullptr);
  const Holonight::ColorTokens tok = canonicalDefaultTokens();
  EXPECT_EQ(tooltip->property("delay").toInt(), 500);
  EXPECT_EQ(tooltip->property("contentItem").value<QObject*>()->property("color").value<QColor>(), tok.textPrimary);
  EXPECT_EQ(tooltip->property("background").value<QObject*>()->property("color").value<QColor>(), tok.surfaceRaised);
}
