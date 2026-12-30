// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QAccessible>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/private/qqmlcontextdata_p.h>
#include <QtQml/private/qqmldata_p.h>
#include <QtQuickTemplates2/private/qquickscrollbar_p.h>

#include <gtest/gtest.h>
#include <holonight/config/config.h>
#include <memory>

namespace {
class RuntimeComposites : public testing::Test {
 protected:
  // GTest-derived tests intentionally share protected fixture state.
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QQmlEngine engine;
  void SetUp() override {
    engine.addImportPath(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)));
  }
  std::unique_ptr<QObject> create(const QByteArray& source) {
    QQmlComponent component(&engine);
    component.setData(source, QUrl());
    auto result = std::unique_ptr<QObject>(component.create());
    EXPECT_NE(result, nullptr) << component.errorString().toStdString();
    return result;
  }
};

void expectOrigin(QObject* object, const QString& suffix) {
  ASSERT_NE(object, nullptr);
  auto* data = QQmlData::get(object);
  ASSERT_NE(data, nullptr);
  QStringList origins;
  for (auto* context = data->context; context != nullptr; context = context->parent().data()) {
    const auto url = context->url().toString();
    origins.append(url);
    if (url.endsWith(suffix)) {
      return;
    }
  }
  FAIL() << "Expected " << suffix.toStdString() << " in " << origins.join(", ").toStdString();
}

QObject* objectProperty(QObject* object, const char* property) {
  return (object != nullptr) ? object->property(property).value<QObject*>() : nullptr;
}

using CoreIsolation = RuntimeComposites;
TEST_F(CoreIsolation, LabelKeepsTypographyLinksWrappingAndOverridesWithoutControls) {
  auto root = create(R"(
import QtQuick
import Holonight.Core
Item {
    property alias body: body
    property alias prefix: prefix
    property alias custom: custom
    property real expectedSize: HolonightTheme.bodySize
    HnLabel { id: body; rawText: "A long label that wraps onto several lines"; width: 70; wrapMode: Text.WordWrap }
    HnLabel { id: prefix; role: HnTypographyRole.MicroHeader; showPrefix: true; prefixText: "# "; rawText: "Header" }
    HnLabel {
        id: custom
        rawText: "ignored"; text: "<a href='https://example.test'>Link</a>"; textFormat: Text.StyledText
        color: "#123456"; palette.link: "#654321"; font.pointSize: 23; font.family: "Monospace"
        property int accessibilityRole: Accessible.role
    }
})");
  ASSERT_NE(root, nullptr);
  auto* body = objectProperty(root.get(), "body");
  auto* prefix = objectProperty(root.get(), "prefix");
  auto* custom = objectProperty(root.get(), "custom");
  ASSERT_NE(body, nullptr);
  ASSERT_NE(prefix, nullptr);
  ASSERT_NE(custom, nullptr);
  EXPECT_EQ(body->property("font").value<QFont>().pointSizeF(), root->property("expectedSize").toReal());
  EXPECT_GT(body->property("implicitHeight").toReal(), body->property("font").value<QFont>().pointSizeF() * 2);
  EXPECT_TRUE(prefix->property("text").toString().contains("# </font>Header"));
  EXPECT_EQ(prefix->property("font").value<QFont>().capitalization(), QFont::AllUppercase);
  EXPECT_EQ(custom->property("color").value<QColor>(), QColor("#123456"));
  EXPECT_EQ(custom->property("linkColor").value<QColor>(), QColor("#654321"));
  EXPECT_EQ(custom->property("font").value<QFont>().pointSize(), 23);
  EXPECT_EQ(custom->property("font").value<QFont>().family(), "Monospace");
  EXPECT_TRUE(custom->property("text").toString().contains("href="));
  auto* accessible = QAccessible::queryAccessibleInterface(custom);
  ASSERT_NE(accessible, nullptr);
  EXPECT_EQ(accessible->role(), QAccessible::StaticText);
  expectOrigin(custom, "/Holonight/Core/HnLabel.qml");
  QFile maps("/proc/self/maps");
  ASSERT_TRUE(maps.open(QIODevice::ReadOnly));
  const auto mappings = maps.readAll();
  EXPECT_FALSE(mappings.contains("/Holonight/libholonight_qml.so"));
  EXPECT_FALSE(mappings.contains("/Holonight/Controls/"));
  EXPECT_FALSE(mappings.contains("/QtQuick/Controls/"));
}

TEST_F(CoreIsolation, WindowPaletteRetargetingAndDestructionStayIndependentOfControls) {
  const auto* const source = R"(
import QtQuick
import Holonight.Core
Window {
    property color appearanceBackground: HoloniightPalette.background
    property color inheritedBackground: palette.window
    palette.text: "#123456"
    property color preservedText: palette.text
})";
  auto first = create(source);
  auto second = create(source);
  auto bridge = create("import Holonight.Core; HnWindowPalette {}");
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  ASSERT_TRUE(bridge);
  const auto target = [&](QObject* object) {
    return bridge->setProperty("window", QVariant::fromValue(qobject_cast<QQuickWindow*>(object)));
  };
  ASSERT_TRUE(target(first.get()));
  EXPECT_EQ(first->property("inheritedBackground"), first->property("appearanceBackground"));
  EXPECT_EQ(first->property("preservedText").value<QColor>(), QColor("#123456"));
  ASSERT_TRUE(target(second.get()));
  auto appearance = HoloNight::Config::defaults();
  appearance.theme.scheme = "holonight-light";
  const auto path = qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE").toStdString();
  const auto dark = first->property("appearanceBackground");
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path));
  ASSERT_TRUE(QTest::qWaitFor([&] { return second->property("appearanceBackground") != dark; }, 5000));
  EXPECT_EQ(first->property("inheritedBackground"), dark);
  EXPECT_EQ(second->property("inheritedBackground"), second->property("appearanceBackground"));
  second.reset();
  EXPECT_EQ(bridge->property("window").value<QQuickWindow*>(), nullptr);
  ASSERT_TRUE(target(first.get()));
  EXPECT_EQ(first->property("inheritedBackground"), first->property("appearanceBackground"));
  ASSERT_TRUE(target(nullptr));
  ASSERT_TRUE(target(first.get()));
  // Queue a refresh, then destroy the bridge before delivery.
  QEvent event(QEvent::ApplicationPaletteChange);
  QCoreApplication::sendEvent(qGuiApp, &event);
  bridge.reset();
  first.reset();
  appearance.theme.scheme = "holonight-dark";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path));
  QCoreApplication::processEvents();
  QFile maps("/proc/self/maps");
  ASSERT_TRUE(maps.open(QIODevice::ReadOnly));
  const auto mappings = maps.readAll();
  EXPECT_FALSE(mappings.contains("/Holonight/libholonight_qml.so"));
  EXPECT_FALSE(mappings.contains("/Holonight/Controls/"));
  EXPECT_FALSE(mappings.contains("/QtQuick/Controls/"));
  EXPECT_FALSE(mappings.contains("libQt6QuickControls2Fusion.so"));
  EXPECT_FALSE(mappings.contains("libQt6QuickControls2Basic.so"));
}

TEST_F(RuntimeComposites, EveryPublicCompositeLoadsAndHonorsDisabledState) {
  QFile qmldir(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)) +
               "/Holonight/Controls/qmldir");
  ASSERT_TRUE(qmldir.open(QIODevice::ReadOnly));
  const auto metadata = '\n' + qmldir.readAll();
  for (const auto& type : QStringLiteral(HOLONIGHT_COMPOSITE_TYPES).split(',')) {
    SCOPED_TRACE(type.toStdString());
    const bool singleton = metadata.contains("\nsingleton " + type.toUtf8() + ' ');
    const auto* const required = type == "HnAppTitle" ? "applicationName: \"Acceptance\"" : "";
    auto root = create((singleton ? QString("import QtQuick\nimport Holonight.Controls\n"
                                            "QtObject { property QtObject instance: %1 }")
                                        .arg(type)
                                  : QString("import QtQuick\nimport Holonight.Controls\n%1 { %2 }").arg(type, required))
                           .toUtf8());
    ASSERT_NE(root, nullptr);
    auto* control = singleton ? objectProperty(root.get(), "instance") : root.get();
    ASSERT_NE(control, nullptr);
    expectOrigin(control, "/Holonight/Controls/" + type + ".qml");
    if (qobject_cast<QQuickItem*>(control) != nullptr) {
      ASSERT_TRUE(control->setProperty("enabled", false));
      EXPECT_FALSE(control->property("enabled").toBool());
      ASSERT_TRUE(control->setProperty("enabled", true));
    }
  }
}

TEST_F(RuntimeComposites, SelectedOriginsIncludeEditorsPopupsDelegatesAndScrollBars) {
  auto root = create(R"(
import QtQuick
import QtQuick.Controls as C
import Holonight.Controls
Window {
    width: 600; height: 600; visible: true
    property alias search: search
    property alias area: area
    property alias combo: combo
    property alias loading: loading
    property alias picker: picker
    HnSearchField { id: search }
    HnTextArea { id: area; y: 50; width: 220 }
    HnIconComboBox { id: combo; x: 280; model: 30 }
    HnLoadingState { id: loading; y: 300 }
    HnColorPicker { id: picker; y: 400 }
})");
  ASSERT_NE(root, nullptr);
  const QString style =
      qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == "Fusion" ? "/QtQuick/Controls/Fusion/" : "/Holonight/";
  expectOrigin(objectProperty(root.get(), "search"), style + "TextField.qml");
  const auto searchFont = objectProperty(root.get(), "search")->property("font").value<QFont>();
  EXPECT_EQ(searchFont.pointSize(), 12);
  EXPECT_EQ(searchFont.family(), "Inter");
  auto* combo = objectProperty(root.get(), "combo");
  expectOrigin(combo, style + "ComboBox.qml");
  EXPECT_EQ(combo->property("font").value<QFont>(), searchFont);
  auto* popup = objectProperty(combo, "popup");
  expectOrigin(popup, style + "Popup.qml");
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  QCoreApplication::processEvents();
  auto* list = objectProperty(popup, "contentItem");
  ASSERT_NE(list, nullptr);
  auto* item = objectProperty(list, "currentItem");
  ASSERT_NE(item, nullptr);
  expectOrigin(item, style + "ItemDelegate.qml");
  auto* attached = qmlAttachedPropertiesObject<QQuickScrollBar>(list);
  ASSERT_NE(attached, nullptr);
  expectOrigin(objectProperty(attached, "vertical"), style + "ScrollBar.qml");
  for (const auto* const name : {"area", "picker"}) {
    auto* composite = objectProperty(root.get(), name);
    QObject* scroll = nullptr;
    QObject* editor = nullptr;
    for (auto* child : composite->findChildren<QObject*>()) {
      if (child->inherits("QQuickScrollView")) {
        scroll = child;
      }
      if (child->inherits("QQuickTextArea")) {
        editor = child;
      }
    }
    ASSERT_NE(scroll, nullptr) << name;
    expectOrigin(scroll, style + "ScrollView.qml");
    attached = qmlAttachedPropertiesObject<QQuickScrollBar>(scroll);
    ASSERT_NE(attached, nullptr);
    expectOrigin(objectProperty(attached, "vertical"), style + "ScrollBar.qml");
    if (QString(name) == "area") {
      expectOrigin(editor, style + "TextArea.qml");
      EXPECT_EQ(editor->property("font").value<QFont>(), searchFont);
    }
  }
  expectOrigin(root->findChild<QObject*>("hnLoadingProgress"), style + "ProgressBar.qml");
  QFile maps("/proc/self/maps");
  ASSERT_TRUE(maps.open(QIODevice::ReadOnly));
  const auto mappings = maps.readAll();
  const auto importRoot = qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)).toUtf8();
  for (const auto* const module : {
           "/Holonight/Core/libholonight_core_qml.so",
           "/Holonight/Controls/libholonight_controls_qml.so",
           "/Holonight/impl/libholonight_impl_qml.so",
       }) {
    EXPECT_TRUE(mappings.contains(importRoot + module)) << module;
  }
}

TEST_F(RuntimeComposites, EmptyIconRoleKeepsVariantListDelegatesTextOnly) {
  QTemporaryDir directory;
  QFile icon(directory.filePath("icon.svg"));
  ASSERT_TRUE(icon.open(QIODevice::WriteOnly));
  icon.write(R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><rect width="16" height="16"/></svg>)");
  icon.close();
  const auto iconUrl = QUrl::fromLocalFile(icon.fileName());
  const QVariantList rows{
      QVariantMap{{"label", "First"}, {"icon", iconUrl}},
      QVariantMap{{"label", "Last"}, {"icon", iconUrl}},
  };
  engine.rootContext()->setContextProperty("variantRows", rows);
  QSignalSpy warnings(&engine, &QQmlEngine::warnings);
  auto root = create(R"(
import QtQuick
import Holonight.Controls
Window {
    width: 600; height: 600; visible: true
    property alias combo: combo
    HnIconComboBox {
        id: combo; width: 240; model: variantRows; textRole: "label"; iconRole: ""
    }
})");
  ASSERT_NE(root, nullptr);
  auto* combo = objectProperty(root.get(), "combo");
  ASSERT_NE(combo, nullptr);
  auto* popup = objectProperty(combo, "popup");
  ASSERT_NE(popup, nullptr);
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  auto* list = objectProperty(popup, "contentItem");
  ASSERT_NE(list, nullptr);
  ASSERT_TRUE(QTest::qWaitFor([&] { return objectProperty(list, "currentItem") != nullptr; }));
  auto* item = objectProperty(list, "currentItem");
  EXPECT_EQ(item->property("text").toString(), "First");
  EXPECT_TRUE(item->property("iconSource").toUrl().isEmpty());
  EXPECT_TRUE(combo->property("currentIconSource").toUrl().isEmpty());
  EXPECT_TRUE(warnings.isEmpty());
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "close"));
  // Nonempty roles still resolve their icon when selection changes.
  ASSERT_TRUE(combo->setProperty("iconRole", "icon"));
  EXPECT_EQ(combo->property("currentIconSource").toUrl(), iconUrl);
  ASSERT_TRUE(combo->setProperty("currentIndex", 1));
  EXPECT_EQ(combo->property("currentIconSource").toUrl(), iconUrl);
  EXPECT_EQ(combo->property("displayText").toString(), "Last");
  EXPECT_TRUE(warnings.isEmpty());
}

TEST_F(RuntimeComposites, PublicVisualHooksAndCallerOverridesRemainAuthoritative) {
  auto root = create(R"(
import QtQuick
import Holonight.Controls
Item {
    property alias search: search
    property alias combo: combo
    property alias area: area
    function undoEdit() { area.undo() }
    function redoEdit() { area.redo() }
    function insertText() { area.insert(0, "hello") }
    function removeText() { area.remove(1, 4) }
    HnSearchField {
        id: search; font.pointSize: 22; color: "#123456"
        background: Rectangle { objectName: "replacement"; implicitWidth: 300; color: "#654321" }
    }
    HnIconComboBox {
        id: combo; font.pointSize: 21; model: ["first", "last"]
        contentItem: Item { objectName: "replacementContent"; implicitWidth: 150; implicitHeight: 25 }
        indicator: Item { implicitWidth: 16; implicitHeight: 16 }
        delegateHeight: 42; maximumVisibleItems: 3
    }
    HnTextArea { id: area; font.pointSize: 20 }
})");
  ASSERT_NE(root, nullptr);
  auto* search = objectProperty(root.get(), "search");
  auto* combo = objectProperty(root.get(), "combo");
  auto* area = objectProperty(root.get(), "area");
  ASSERT_NE(search, nullptr);
  ASSERT_NE(combo, nullptr);
  ASSERT_NE(area, nullptr);
  EXPECT_EQ(search->property("font").value<QFont>().pointSize(), 22);
  EXPECT_EQ(search->property("color").value<QColor>(), QColor("#123456"));
  EXPECT_EQ(objectProperty(search, "background")->objectName(), "replacement");
  EXPECT_EQ(combo->property("font").value<QFont>().pointSize(), 21);
  EXPECT_EQ(objectProperty(combo, "contentItem")->objectName(), "replacementContent");
  EXPECT_EQ(combo->property("delegateHeight").toReal(), 42);
  EXPECT_EQ(combo->property("maximumVisibleItems").toInt(), 3);
  EXPECT_EQ(area->property("font").value<QFont>().pointSize(), 20);
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "insertText"));
  EXPECT_EQ(area->property("text").toString(), "hello");
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "undoEdit"));
  EXPECT_EQ(area->property("text").toString(), "");
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "redoEdit"));
  EXPECT_EQ(area->property("text").toString(), "hello");
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "removeText"));
  EXPECT_EQ(area->property("text").toString(), "ho");
}

TEST_F(RuntimeComposites, PasswordMaskingInputHintsAndLengthLimitsSurviveRuntimeStyle) {
  auto root = create(R"(
import QtQuick
import QtQuick.Controls as C
import Holonight.Controls
Item {
    C.TextField {
        objectName: "standard"; text: "secret"; maximumLength: 5
        echoMode: TextInput.Password; passwordCharacter: "*"
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
    }
    HnSearchField {
        objectName: "search"; text: "secret"; maximumLength: 5
        echoMode: TextInput.Password; passwordCharacter: "*"
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
    }
    HnTextArea { objectName: "area"; inputMethodHints: Qt.ImhNoPredictiveText; maximumLength: 3 }
})");
  ASSERT_NE(root, nullptr);
  for (const char* name : {"standard", "search"}) {
    auto* field = root->findChild<QObject*>(name);
    ASSERT_NE(field, nullptr);
    EXPECT_EQ(field->property("text").toString(), "secre");
    EXPECT_EQ(field->property("displayText").toString(), "*****");
    const int hints = Qt::ImhSensitiveData | Qt::ImhNoPredictiveText;
    EXPECT_EQ(field->property("inputMethodHints").toInt() & hints, hints);
    ASSERT_TRUE(field->setProperty("maximumLength", 0));
    ASSERT_TRUE(field->setProperty("text", "abc"));
    EXPECT_TRUE(field->property("text").toString().isEmpty());
    EXPECT_TRUE(field->property("displayText").toString().isEmpty());
  }
  auto* area = root->findChild<QObject*>("area");
  ASSERT_NE(area, nullptr);
  QObject* editor = nullptr;
  for (auto* child : area->findChildren<QObject*>()) {
    if (child->inherits("QQuickTextArea")) {
      editor = child;
    }
  }
  ASSERT_NE(editor, nullptr);
  EXPECT_EQ(editor->property("inputMethodHints").toInt(), int(Qt::ImhNoPredictiveText));
  ASSERT_TRUE(area->setProperty("inputMethodHints", int(Qt::ImhDigitsOnly)));
  EXPECT_EQ(editor->property("inputMethodHints").toInt(), int(Qt::ImhDigitsOnly));
  ASSERT_TRUE(area->setProperty("text", "abcdef"));
  EXPECT_EQ(area->property("text").toString(), "abc");
  ASSERT_TRUE(area->setProperty("maximumLength", 0));
  ASSERT_TRUE(area->setProperty("text", "new input"));
  EXPECT_TRUE(area->property("text").toString().isEmpty());
}

TEST_F(RuntimeComposites, EditingErrorFramesContentReplacementAndReload) {
  auto root = create(R"(
import QtQuick
import Holonight.Core
import Holonight.Controls
Window {
    width: 500; height: 500; visible: true
    property alias search: search
    property alias area: area
    property color urgent: HoloniightPalette.borderUrgent
    property color surface: HoloniightPalette.surface
    function reload() { HoloniightPalette.reload(); HolonightTheme.reload(); HnAppearance.reload() }
    function edit() { area.insert(0, "abcdef"); area.select(1, 4) }
    function unwrap() { area.wrapMode = TextEdit.NoWrap }
    function wrap() { area.wrapMode = TextEdit.Wrap }
    function replaceSlots() { search.leadingContent = slot; search.trailingContent = slot; area.footerContent = slot }
    Component { id: slot; Item { implicitWidth: 24; implicitHeight: 20 } }
    HnSearchField { id: search; width: 240; text: "query"; hasError: true }
    HnTextArea { id: area; y: 60; width: 130; minimumVisibleLines: 1; maximumVisibleLines: 2; maximumLength: 5; hasError: true }
})");
  ASSERT_NE(root, nullptr);
  auto* search = objectProperty(root.get(), "search");
  auto* area = objectProperty(root.get(), "area");
  ASSERT_NE(search, nullptr);
  ASSERT_NE(area, nullptr);
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "edit"));
  EXPECT_EQ(area->property("text").toString(), "abcde");
  EXPECT_EQ(area->property("selectedText").toString(), "bcd");
  EXPECT_EQ(area->property("selectionStart").toInt(), 1);
  EXPECT_EQ(area->property("selectionEnd").toInt(), 4);
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "replaceSlots"));
  QCoreApplication::processEvents();
  EXPECT_GT(search->property("leftPadding").toReal(), 24);
  EXPECT_GT(search->property("rightPadding").toReal(), 24);
  EXPECT_EQ(area->findChild<QQuickItem*>("hnTextAreaFooter")->implicitHeight(), 20);
  auto* clear = search->findChild<QObject*>("hnSearchClearButton");
  ASSERT_NE(clear, nullptr);
  ASSERT_TRUE(QMetaObject::invokeMethod(clear, "clicked"));
  EXPECT_TRUE(search->property("text").toString().isEmpty());
  ASSERT_TRUE(area->setProperty("maximumLength", -1));
  ASSERT_TRUE(area->setProperty("text", QString("long words ").repeated(50)));
  QCoreApplication::processEvents();
  EXPECT_TRUE(area->property("overflow").toBool());
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "unwrap"));
  QCoreApplication::processEvents();
  EXPECT_FALSE(area->property("overflow").toBool());
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "wrap"));
  QCoreApplication::processEvents();
  EXPECT_TRUE(area->property("overflow").toBool());
  auto* background = qobject_cast<QQuickItem*>(objectProperty(search, "background"));
  ASSERT_NE(background, nullptr);
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return background->property("color").value<QColor>() == root->property("surface").value<QColor>(); }));
  const auto initial = background->property("color").value<QColor>();
  auto appearance = HoloNight::Config::defaults();
  appearance.theme.scheme = "holonight-light";
  const auto path = qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE").toStdString();
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path));
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "reload"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return background->property("color").value<QColor>() != initial; }));
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return background->property("color").value<QColor>() == root->property("surface").value<QColor>(); }));
  auto* border = objectProperty(background, "border");
  ASSERT_NE(border, nullptr);
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return border->property("color").value<QColor>() == root->property("urgent").value<QColor>(); }));
  search->setProperty("enabled", false);
  EXPECT_EQ(background->opacity(), 0.5);
  EXPECT_FALSE(search->property("clearButtonVisible").toBool());
  appearance.theme.scheme = "holonight-dark";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(appearance, path));
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "reload"));
}
}  // namespace

TEST_F(CoreIsolation, ButtonSurfaceStatePrecedenceIsIndependentOfControls) {
  auto root = create(R"(
import QtQuick
import Holonight.Core
HnButtonSurface {
    width: 48; height: 48
    property color surface: HoloniightPalette.surface
    property color hoverSurface: HoloniightPalette.surfaceHover
    property color focusBorder: HoloniightPalette.borderFocus
    property color passiveBorder: HoloniightPalette.borderPassive
    property real compactRadius: HnMetrics.internalSpacing(HnControlSize.Compact)
    property real borderWidth: border.width
    property color borderColor: border.color
})");
  ASSERT_TRUE(root);
  EXPECT_EQ(root->property("color").value<QColor>().alpha(), 0);
  EXPECT_EQ(root->property("radius"), root->property("compactRadius"));
  root->setProperty("floating", true);
  EXPECT_NEAR(root->property("color").value<QColor>().alphaF(), 0.85, 0.01);
  EXPECT_EQ(root->property("borderColor"), root->property("passiveBorder"));
  root->setProperty("hovered", true);
  EXPECT_EQ(root->property("color"), root->property("hoverSurface"));
  root->setProperty("pressed", true);
  EXPECT_EQ(root->property("color"), root->property("surface"));
  root->setProperty("focusVisible", true);
  EXPECT_EQ(root->property("borderColor"), root->property("focusBorder"));
  root->setProperty("cornerRadius", 24);
  EXPECT_EQ(root->property("radius").toReal(), 24);
}

TEST_F(RuntimeComposites, PopupCardGeometryClosePolicyAndAccessibleButton) {
  auto root = create(R"(
import QtQuick
import QtQuick.Controls as C
import Holonight.Core
import Holonight.Controls
Window {
    id: window
    width: 600; height: 400; visible: true
    property alias card: card
    property alias closeButton: closeButton
    HnPopupCard {
        id: card
        parent: window.C.Overlay.overlay
        dimmerObjectName: "testCardDimmer"
        contentItem: Item {
            implicitHeight: 500
            HnPopupCloseButton {
                id: closeButton
                Accessible.name: "Close test card"
                onClicked: card.close()
            }
        }
    }
})");
  ASSERT_TRUE(root);
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  auto* card = objectProperty(root.get(), "card");
  auto* button = objectProperty(root.get(), "closeButton");
  ASSERT_NE(window, nullptr);
  ASSERT_NE(card, nullptr);
  ASSERT_NE(button, nullptr);
  const QString style =
      qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == "Fusion" ? "/QtQuick/Controls/Fusion/" : "/Holonight/";
  expectOrigin(card, style + "Popup.qml");
  expectOrigin(button, style + "Button.qml");
  EXPECT_EQ(card->property("maximumWidth").toReal(), 480);
  EXPECT_EQ(card->property("viewportMargin").toReal(), 12);
  EXPECT_EQ(card->property("padding").toReal(), 16);
  EXPECT_NEAR(card->property("dimmerOpacity").toReal(), 0.22, 0.001);
  EXPECT_TRUE(card->property("modal").toBool());
  auto* accessible = QAccessible::queryAccessibleInterface(button);
  ASSERT_NE(accessible, nullptr);
  EXPECT_EQ(accessible->text(QAccessible::Name), "Close test card");
  ASSERT_TRUE(QMetaObject::invokeMethod(card, "open"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return card->property("opened").toBool(); }));
  ASSERT_TRUE(QTest::qWaitFor([&] { return card->property("width").toReal() == 480; }));
  EXPECT_EQ(card->property("height").toReal(), 376);
  EXPECT_EQ(card->property("x").toReal(), 60);
  EXPECT_EQ(card->property("y").toReal(), 12);
  window->resize(320, 240);
  ASSERT_TRUE(QTest::qWaitFor([&] { return card->property("width").toReal() == 296; }));
  EXPECT_EQ(card->property("height").toReal(), 216);
  QTest::keyClick(window, Qt::Key_Escape);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !card->property("visible").toBool(); }));
  ASSERT_TRUE(QMetaObject::invokeMethod(card, "open"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return card->property("opened").toBool(); }));
  ASSERT_TRUE(QMetaObject::invokeMethod(button, "click"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !card->property("visible").toBool(); }));
  ASSERT_TRUE(QMetaObject::invokeMethod(card, "open"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return card->property("opened").toBool(); }));
  QTest::mouseClick(window, Qt::LeftButton, {}, QPoint(3, 3));
  EXPECT_TRUE(QTest::qWaitFor([&] { return !card->property("visible").toBool(); }));
  card->setProperty("maximumWidth", 200);
  card->setProperty("viewportMargin", 20);
  EXPECT_EQ(card->property("width").toReal(), 200);
  EXPECT_EQ(card->property("height").toReal(), 200);
}

TEST_F(CoreIsolation, CommandModelWorksWithCustomPresentation) {
  auto root = create(R"(
import QtQuick
import Holonight.Core
Item {
    property string invoked
    property HnCommandModel commands: HnCommandModel {
        HnCommand { commandId: "first"; title: "Quick Look"; keywords: ["preview"] }
        HnCommand { commandId: "close"; title: "Close"; aliases: ["q"]; onTriggered: invoked = commandId }
        HnCommand { commandId: "third"; title: "Éclair"; enabled: false }
    }
    property string current: commands.currentCommandId
    ListView { model: parent.commands; delegate: Text { required property string title; text: title } }
})");
  ASSERT_TRUE(root);
  auto* model = objectProperty(root.get(), "commands");
  ASSERT_NE(model, nullptr);
  auto current = [&] { return root->property("current").toString(); };
  EXPECT_EQ(current(), "first");
  model->setProperty("query", "q");
  EXPECT_EQ(current(), "close");
  EXPECT_TRUE(QMetaObject::invokeMethod(model, "activateCurrent"));
  EXPECT_EQ(root->property("invoked").toString(), "close");
  model->setProperty("query", "qlk");
  EXPECT_EQ(current(), "first");
#ifdef HOLONIGHT_COMMAND_SEARCH
  model->setProperty("query", "look quick");
  EXPECT_EQ(current(), "first");
  model->setProperty("query", "preview qlk");
  EXPECT_EQ(current(), "first");
#endif
  model->setProperty("query", "PREVIEW");
  EXPECT_EQ(current(), "first");
  model->setProperty("query", "é");
  EXPECT_EQ(model->property("count").toInt(), 1);
  EXPECT_TRUE(current().isEmpty());
  model->setProperty("query", "absent");
  EXPECT_EQ(model->property("count").toInt(), 0);
}

TEST_F(RuntimeComposites, CommandPaletteDismissesAndActivatesAfterClosing) {
  auto root = create(R"(
import QtQuick
import QtQuick.Controls as C
import Holonight.Core
import Holonight.Controls
C.ApplicationWindow {
    width: 420; height: 280; visible: true
    property int calls: 0
    HnCommandPalette {
        id: popup
        objectName: "palettePopup"
        commandModel: HnCommandModel {
            HnCommand { commandId: "first"; title: "One" }
            HnCommand { commandId: "second"; title: "Two"; onTriggered: calls += popup.visible ? 100 : 1 }
        }
    }
})");
  ASSERT_TRUE(root);
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  auto* popup = root->findChild<QObject*>("palettePopup");
  ASSERT_NE(popup, nullptr);
  auto open = [&] {
    QMetaObject::invokeMethod(popup, "open");
    return QTest::qWaitFor([&] {
      return popup->property("opened").toBool() && window->activeFocusItem() &&
             window->activeFocusItem()->objectName() == "commandQuery";
    });
  };
  ASSERT_TRUE(open());
  QTest::keyClick(window, Qt::Key_W);
  QTest::keyClick(window, Qt::Key_Escape);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !popup->property("visible").toBool(); }));
  ASSERT_TRUE(open());
  QTest::keyClick(window, Qt::Key_Down);
  QTest::keyClick(window, Qt::Key_Return);
  EXPECT_TRUE(QTest::qWaitFor([&] { return root->property("calls").toInt() == 1; }));
}

TEST_F(CoreIsolation, DynamicCommandsTrackAvailabilityAndLifetime) {
  auto root = create(R"(
import QtQuick
import Holonight.Core
Item {
    property HnCommandModel commands: HnCommandModel {
        HnCommand { commandId: "first"; title: "First" }
    }
    property HnCommand extra: HnCommand {
        commandId: "extra"
        title: "Second"
        onTriggered: commands.unregisterCommand(extra)
    }
    property Component factory: Component { HnCommand { commandId: "temporary"; title: "Temporary" } }
    property var temporary
    function exercise() {
        if (!commands.registerCommand(extra) || commands.registerCommand(extra))
            return false
        commands.moveSelection(1)
        extra.title = "Changed"
        if (commands.currentCommandId !== "extra")
            return false
        extra.enabled = false
        if (commands.activate("extra") || commands.currentCommandId !== "first")
            return false
        extra.visible = false
        if (commands.count !== 1)
            return false
        extra.visible = true
        extra.enabled = true
        if (!commands.activate("extra") || commands.count !== 1)
            return false
        temporary = factory.createObject(this)
        return commands.registerCommand(temporary)
    }
})");
  ASSERT_TRUE(root);
  QVariant success;
  QTest::ignoreMessage(QtWarningMsg, "HnCommandModel: missing or duplicate command ID");
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "exercise", Q_RETURN_ARG(QVariant, success)));
  ASSERT_TRUE(success.toBool());
  auto* model = objectProperty(root.get(), "commands");
  ASSERT_NE(model, nullptr);
  EXPECT_EQ(model->property("count").toInt(), 2);
  auto* temporary = objectProperty(root.get(), "temporary");
  ASSERT_NE(temporary, nullptr);
  temporary->deleteLater();
  EXPECT_TRUE(QTest::qWaitFor([&] { return model->property("count").toInt() == 1; }));
}
