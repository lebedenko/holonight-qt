// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "palette_p.h"
#include "themeresolver.h"

#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSurfaceFormat>
#include <QTemporaryDir>
#include <QTest>
#include <QtQuickTemplates2/private/qquickcontrol_p.h>

#include <algorithm>
#include <gtest/gtest.h>
#include <holonight/config/config.h>
#include <memory>

namespace {
Holonight::ColorTokens appearanceTokens();

QColor logicalPixel(const QImage& image, const QQuickWindow* window, int pixel_x, int pixel_y) {
  // grabWindow() returns physical pixels, but the software backend leaves the
  // image's DPR metadata at 1. Use the window's actual rendering ratio.
  return image.pixelColor(qRound(pixel_x * window->devicePixelRatio()), qRound(pixel_y * window->devicePixelRatio()));
}

bool selectionBlockMatches(const QImage& rendered, const QQuickWindow* window, const QPoint& point,
                           const QColor& color) {
  for (int row = -1; row <= 1; ++row) {
    for (int column = -1; column <= 1; ++column) {
      if (logicalPixel(rendered, window, point.x() + column, point.y() + row) != color) {
        return false;
      }
    }
  }
  return true;
}

class QuickPalette : public testing::Test {
 protected:
  // GTest-derived tests intentionally share protected fixture state.
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QPalette saved = QGuiApplication::palette();
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QQmlEngine engine;
  void SetUp() override {
    QCoreApplication::processEvents();
    engine.addImportPath(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)));
  }
  void TearDown() override {
    QGuiApplication::setPalette(saved);
    QCoreApplication::processEvents();
  }
  std::unique_ptr<QObject> create(const QByteArray& source) {
    QQmlComponent component(&engine);
    component.setData(source, QUrl());
    auto result = std::unique_ptr<QObject>(component.create());
    EXPECT_TRUE(result) << component.errorString().toStdString();
    return result;
  }
};

TEST_F(QuickPalette, ApplicationBlackWhiteBlackUpdatesEditableColors) {
  auto window = create(
      "import QtQuick; import Holonight; Window { TextField { objectName: 'field'; text: 'sample'; placeholderText: "
      "'hint' } }");
  ASSERT_TRUE(window);
  auto* field = window->findChild<QObject*>("field");
  ASSERT_TRUE(field);
  auto* background = field->property("background").value<QQuickItem*>();
  ASSERT_TRUE(background);
  for (const QColor base : {QColor(Qt::black), QColor(Qt::white), QColor(Qt::black)}) {
    QPalette palette;
    const QColor text = base == Qt::black ? Qt::white : Qt::black;
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::PlaceholderText, QColor("#9374ab"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    palette.setColor(QPalette::Accent, Qt::green);
#endif
    palette.setColor(QPalette::Highlight, base == Qt::white ? QColor("#00557799") : QColor("#80557799"));
    palette.setColor(QPalette::HighlightedText, QColor("#c0ffeedd"));
    QGuiApplication::setPalette(palette);
    QCoreApplication::processEvents();
    EXPECT_EQ(background->property("color").value<QColor>(), base);
    EXPECT_EQ(field->property("color").value<QColor>(), text);
    EXPECT_EQ(field->property("placeholderTextColor").value<QColor>(), QColor("#9374ab"));
    auto* resolver = field->property("controlColors").value<QObject*>();
    ASSERT_TRUE(resolver);
    EXPECT_EQ(resolver->property("colors").toMap().value("borderFocus").value<QColor>(),
              appearanceTokens().borderFocus);
    EXPECT_EQ(field->property("selectionColor").value<QColor>(), palette.color(QPalette::Highlight));
    EXPECT_EQ(field->property("selectedTextColor").value<QColor>(), palette.color(QPalette::HighlightedText));
  }
}

TEST_F(QuickPalette, FallbackPickerFooterUsesAppearanceAndPreservesLightOverrideOnReopen) {
  const auto tokens = appearanceTokens();
  for (const auto* type : {"FontDialog", "ColorDialog", "FileDialog"}) {
    SCOPED_TRACE(type);
    auto object = create(QByteArray(R"(
      import QtQuick
      import QtQuick.Controls as C
      import QtQuick.Dialogs as D
      C.ApplicationWindow {
        visible: true; width: 900; height: 800
        D.)") + type + R"( { id: picker; objectName: "picker" }
        function openPicker() { picker.open() }
      }
    )");
    ASSERT_TRUE(object);
    ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "openPicker"));
    QObject* implementation = nullptr;
    ASSERT_TRUE(QTest::qWaitFor([&] {
      for (auto* child : object->findChildren<QObject*>()) {
        if (child->inherits((QByteArray("QQuick") + type + "Impl").constData())) {
          implementation = child;
          return child->property("visible").toBool();
        }
      }
      return false;
    }));
    ASSERT_TRUE(implementation) << "Expected the actual Qt Quick fallback dialog implementation";
    auto* footer = implementation->property("footer").value<QQuickItem*>();
    ASSERT_TRUE(footer);
    EXPECT_EQ(footer->property("color").value<QColor>(), tokens.surfaceRaised);
    auto* palette = implementation->property("palette").value<QObject*>();
    ASSERT_TRUE(palette);
    for (const auto scheme : {
             Holonight::ThemeSchemeKind::HoloNightDark,
             Holonight::ThemeSchemeKind::HoloNightLight,
             Holonight::ThemeSchemeKind::HoloNightDark,
         }) {
      const auto transition = Holonight::tokensForScheme(scheme);
      QGuiApplication::setPalette(Holonight::buildPalette(transition));
      QCoreApplication::processEvents();
      EXPECT_EQ(footer->property("color").value<QColor>(), transition.surfaceRaised);
    }
    ASSERT_TRUE(palette->setProperty("light", QColor("#80445566")));
    auto* picker = object->findChild<QObject*>("picker");
    for (const auto base : {Qt::black, Qt::white, Qt::black}) {
      QPalette application;
      application.setColor(QPalette::Base, base);
      application.setColor(QPalette::Light, QColor("#80998877"));
      QGuiApplication::setPalette(application);
      QCoreApplication::processEvents();
      ASSERT_TRUE(QMetaObject::invokeMethod(picker, "close"));
      ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "openPicker"));
      QCoreApplication::processEvents();
      EXPECT_EQ(footer->property("color").value<QColor>(), QColor("#80445566"));
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(picker, "close"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !picker->property("visible").toBool(); }));
    QGuiApplication::setPalette(saved);
    QCoreApplication::processEvents();
  }
}

TEST_F(QuickPalette, CreatingAndDestroyingSettingsControlsDoesNotMutateApplicationPalette) {
  QPalette application = saved;
  application.setColor(QPalette::Active, QPalette::Light, QColor("#80112233"));
  application.setColor(QPalette::Inactive, QPalette::Light, QColor("#40445566"));
  application.setColor(QPalette::Disabled, QPalette::Light, QColor("#20778899"));
  QGuiApplication::setPalette(application);
  for (int repeat = 0; repeat < 3; ++repeat) {
    auto page = create(R"(
      import QtQuick
      import QtQuick.Controls as C
      C.ApplicationWindow {
        C.ComboBox { model: ["Default", "Dark", "Light"] }
        C.TextField { palette.text: "#80776655" }
      }
    )");
    ASSERT_TRUE(page);
    QCoreApplication::processEvents();
    EXPECT_EQ(QGuiApplication::palette(), application);
    EXPECT_EQ(QGuiApplication::palette().resolveMask(), application.resolveMask());
    page.reset();
    QCoreApplication::processEvents();
    EXPECT_EQ(QGuiApplication::palette(), application);
  }
}
}  // namespace

namespace {
TEST_F(QuickPalette, PartialInheritanceChildOverrideSiblingIsolationAndReset) {
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    ItemDelegate {
        palette.base: "#123456"
        TextField { objectName: "first"; palette.text: "#fedcba" }
        TextField { objectName: "second" }
        TextField {
            objectName: "child"
            palette.base: "transparent"
            function resetBase() { palette.base = undefined }
        }
    }
})");
  ASSERT_TRUE(window);
  auto* first = window->findChild<QObject*>("first");
  auto* second = window->findChild<QObject*>("second");
  auto* child = window->findChild<QObject*>("child");
  ASSERT_TRUE(first && second && child);
  auto background = [](QObject* object) {
    return object->property("background").value<QQuickItem*>()->property("color").value<QColor>();
  };
  EXPECT_EQ(background(first), QColor("#123456"));
  EXPECT_EQ(background(second), QColor("#123456"));
  EXPECT_EQ(background(child), QColor(Qt::transparent));
  EXPECT_EQ(first->property("color").value<QColor>(), QColor("#fedcba"));
  EXPECT_NE(second->property("color").value<QColor>(), QColor("#fedcba"));
  ASSERT_TRUE(QMetaObject::invokeMethod(child, "resetBase"));
  EXPECT_EQ(background(child), QColor("#123456"));
}

TEST_F(QuickPalette, DisabledAndInactiveGroupsPreserveExplicitAlpha) {
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    TextField {
        objectName: "field"
        palette.active.text: "#123456"
        palette.inactive.text: "#abcdef"
        palette.disabled.text: "#80654321"
        palette.disabled.base: "#40224466"
    }
})");
  ASSERT_TRUE(window);
  auto* field = window->findChild<QObject*>("field");
  ASSERT_TRUE(field);
  EXPECT_EQ(field->property("color").value<QColor>(), QColor("#abcdef"));
  field->setProperty("enabled", false);
  EXPECT_EQ(field->property("color").value<QColor>(), QColor("#80654321"));
  auto* background = field->property("background").value<QQuickItem*>();
  EXPECT_EQ(background->property("color").value<QColor>(), QColor("#40224466"));
  EXPECT_EQ(background->opacity(), 1.0);
}

TEST_F(QuickPalette, AccentOverrideDoesNotChangeUnrelatedSurfaces) {
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    TextField { objectName: "defaultField" }
    TextField { objectName: "accentField"; palette.highlight: "#80882266" }
})");
  ASSERT_TRUE(window);
  auto* normal = window->findChild<QObject*>("defaultField");
  auto* accent = window->findChild<QObject*>("accentField");
  ASSERT_TRUE(normal && accent);
  auto background = [](QObject* object) {
    return object->property("background").value<QQuickItem*>()->property("color").value<QColor>();
  };
  EXPECT_EQ(background(normal), background(accent));
  EXPECT_EQ(normal->property("color"), accent->property("color"));
  EXPECT_EQ(accent->property("selectionColor").value<QColor>(), QColor("#80882266"));
}
}  // namespace

namespace {
Holonight::ColorTokens appearanceTokens() {
  auto loaded = HoloNight::Config::load(*HoloNight::Config::resolveAppearancePath().value);
  return Holonight::ThemeResolver::resolve(*Holonight::resolveAppearance(loaded.value->appearance).value);
}

void expectSelectionPalette(QObject* control, const char* type, bool in_window, const Holonight::ColorTokens& tokens) {
  QObject* editor = control;
  if (!editor->property("selectionColor").isValid()) {
    editor = nullptr;
    for (auto* child : control->findChildren<QObject*>()) {
      if (child->property("selectionColor").isValid()) {
        editor = child;
        break;
      }
    }
  }
  ASSERT_TRUE(editor);
  auto expectPair = [&](const QColor& background, const QColor& foreground) {
    EXPECT_EQ(editor->property("selectionColor").value<QColor>(), background);
    EXPECT_EQ(editor->property("selectedTextColor").value<QColor>(), foreground);
  };
  for (const bool read_only : {false, true}) {
    if (control->property("editable").isValid()) {
      ASSERT_TRUE(control->setProperty("editable", !read_only));
    } else {
      ASSERT_TRUE(control->setProperty("readOnly", read_only));
    }
    expectPair(tokens.primary, tokens.onPrimary);
  }
  // SpinBox owns its editor's colors; its public palette is on the control.
  auto* palette_owner = QByteArray(type) == "C.SpinBox" ? control : editor;
  auto* palette = palette_owner->property("palette").value<QObject*>();
  ASSERT_TRUE(palette);
  for (const auto* group : {"active", "inactive"}) {
    auto* group_palette = palette->property(group).value<QObject*>();
    ASSERT_TRUE(group_palette);
    ASSERT_TRUE(
        group_palette->setProperty("highlight", QColor(group == QByteArray("active") ? "#60112233" : "#90445566")));
    ASSERT_TRUE(group_palette->setProperty("highlightedText", QColor("#c0eeddcc")));
  }
  expectPair(QColor(in_window ? "#90445566" : "#60112233"), QColor("#c0eeddcc"));
  for (const auto background : {QColor("#40556677"), QColor("#00556677")}) {
    ASSERT_TRUE(palette->setProperty("highlight", background));
    ASSERT_TRUE(palette->setProperty("highlightedText", QColor("#80776655")));
    expectPair(background, QColor("#80776655"));
  }
  auto* disabled = palette->property("disabled").value<QObject*>();
  ASSERT_TRUE(disabled);
  ASSERT_TRUE(disabled->setProperty("highlight", QColor("#20556677")));
  ASSERT_TRUE(disabled->setProperty("highlightedText", QColor("#40776655")));
  ASSERT_TRUE(control->setProperty("enabled", false));
  expectPair(QColor("#20556677"), QColor("#40776655"));
}

TEST_F(QuickPalette, TextSelectionUsesPrimaryPairAndPreservesPaletteOverrides) {
  const auto tokens = appearanceTokens();
  for (const auto* type : {"C.TextField", "C.TextArea", "C.SpinBox", "HnSearchField", "HnTextArea"}) {
    SCOPED_TRACE(type);
    for (const bool in_window : {false, true}) {
      SCOPED_TRACE(in_window ? "inactive window" : "active standalone");
      const QByteArray imports = "import QtQuick; import QtQuick.Controls as C; import Holonight.Controls; ";
      auto object = create(imports + (in_window ? "Window { " : "") + type + " { objectName: 'control' }" +
                           (in_window ? " }" : ""));
      ASSERT_TRUE(object);
      auto* control = in_window ? object->findChild<QObject*>("control") : object.get();
      ASSERT_TRUE(control);
      ASSERT_NO_FATAL_FAILURE(expectSelectionPalette(control, type, in_window, tokens));
    }
  }
  auto combo = create("import Holonight.Controls; HnIconComboBox { editable: true }");
  ASSERT_TRUE(combo);
  auto* editor = combo->property("contentItem").value<QQuickItem*>();
  ASSERT_TRUE(editor);
  EXPECT_EQ(editor->property("selectionColor").value<QColor>(), tokens.primary);
  EXPECT_EQ(editor->property("selectedTextColor").value<QColor>(), tokens.onPrimary);
}

TEST_F(QuickPalette, OffscreenRenderingTextSelectionUsesOpaquePrimary) {
  const auto tokens = appearanceTokens();
  for (const auto* type : {"TextField", "TextArea"}) {
    SCOPED_TRACE(type);
    auto object = create(QByteArray("import QtQuick; import Holonight; Window { ") +
                         "width: 300; height: 80; visible: true; " + type + R"( {
        objectName: "editor"; width: 280; height: 60
        text: "M          M"; font.pixelSize: 24
        persistentSelection: true
    } })");
    ASSERT_TRUE(object);
    auto* window = qobject_cast<QQuickWindow*>(object.get());
    ASSERT_TRUE(window);
    auto* editor = window->findChild<QQuickItem*>("editor");
    ASSERT_TRUE(editor);
    for (const bool read_only : {false, true}) {
      ASSERT_TRUE(editor->setProperty("readOnly", read_only));
      ASSERT_TRUE(QMetaObject::invokeMethod(editor, "selectAll"));
      EXPECT_EQ(editor->property("selectedText").toString(), "M          M");
      // Sample a block inside the selected spaces, away from glyphs and borders.
      // Its position follows text layout rather than assuming a particular font.
      QRectF space;
      ASSERT_TRUE(QMetaObject::invokeMethod(editor, "positionToRectangle", Q_RETURN_ARG(QRectF, space), Q_ARG(int, 5)));
      const auto point = editor->mapToScene(space.center()).toPoint();
      EXPECT_TRUE(QTest::qWaitFor(
          [&] {
            const auto rendered = window->grabWindow();
            if (rendered.isNull()) {
              return false;
            }
            return selectionBlockMatches(rendered, window, point, tokens.primary);
          },
          2000));
    }
  }
}

TEST_F(QuickPalette, SelectedRowOverridesAndValidationKeepKeyboardFocusIndependent) {
  QPalette palette;
  palette.setColor(QPalette::Highlight, QColor("#80665544"));
  palette.setColor(QPalette::HighlightedText, QColor("#40776655"));
  QGuiApplication::setPalette(palette);
  auto root = create(R"(
import QtQuick
import Holonight
import Holonight.Controls
Window {
    width: 300; height: 240; visible: true
    ItemDelegate { objectName: "standard"; checked: true }
    HnActionDelegate {
        objectName: "row"; y: 40; width: 260; checked: true
        title: "Folder"; description: "Subtitle"; metadata: "12"
        iconSource: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"
        palette.highlight: "transparent"
        palette.highlightedText: "#80887766"
    }
    HnSearchField { objectName: "field"; y: 130; hasError: true }
    HnChoiceCard { objectName: "card"; y: 176; checked: true; title: "Selected" }
})");
  ASSERT_TRUE(root);
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
  QTest::mouseMove(window, QPoint(290, 230));
  auto* standard = root->findChild<QQuickItem*>("standard");
  auto* row = root->findChild<QQuickItem*>("row");
  ASSERT_TRUE(standard && row);
  EXPECT_EQ(standard->property("contentForeground").value<QColor>(), QColor("#40776655"));
  auto* fill = row->findChild<QQuickItem*>("hnSelectableDelegateSelectedOverlay");
  ASSERT_TRUE(fill);
  EXPECT_EQ(fill->property("color").value<QColor>(), QColor(Qt::transparent));
  const QColor foreground("#80887766");
  EXPECT_EQ(row->property("contentForeground").value<QColor>(), foreground);
  EXPECT_EQ(row->property("secondaryForeground").value<QColor>(), foreground);
  auto* icon = row->property("leadingItem").value<QQuickItem*>();
  auto* chevron = row->property("trailingItem").value<QQuickItem*>();
  ASSERT_TRUE(icon && chevron);
  EXPECT_EQ(icon->property("resolvedColor").value<QColor>(), foreground);
  EXPECT_EQ(chevron->property("color").value<QColor>(), foreground);
  const auto tokens = appearanceTokens();
  for (const char* name : {"field", "card"}) {
    auto* control = root->findChild<QQuickItem*>(name);
    ASSERT_TRUE(control);
    auto* ring = control->findChild<QQuickItem*>("hnFocusRing");
    ASSERT_TRUE(ring);
    const auto size = control->size();
    control->forceActiveFocus(Qt::BacktabFocusReason);
    ASSERT_TRUE(ring->isVisible());
    EXPECT_EQ(control->size(), size);
    const auto rendered = window->grabWindow();
    const int controlY = qRound(control->y());
    if (control->property("hasError").toBool()) {
      EXPECT_EQ(logicalPixel(rendered, window, 80, controlY), tokens.borderUrgent);
    } else {
      auto* selection = control->findChild<QQuickItem*>("hnChoiceCardSelectedOverlay");
      ASSERT_TRUE(selection);
      EXPECT_EQ(selection->property("color").value<QColor>(), QColor("#80665544"));
      EXPECT_EQ(control->property("contentForeground").value<QColor>(), QColor("#40776655"));
      auto* border = selection->property("border").value<QObject*>();
      ASSERT_TRUE(border);
      EXPECT_EQ(border->property("color").value<QColor>(), QColor("#80665544"));
    }
    EXPECT_EQ(logicalPixel(rendered, window, 80, controlY + qRound(ring->y())), tokens.borderFocus);
    standard->forceActiveFocus(Qt::TabFocusReason);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(80, controlY + 12));
    EXPECT_FALSE(ring->isVisible());
  }
}

TEST_F(QuickPalette, SelectionStylesKeepExplicitFillsAndThumbnailArtwork) {
  auto root = create(R"(
import QtQuick
import Holonight.Controls
Window {
    width: 240; height: 160; visible: true
    HnListDelegate { objectName: "solid"; width: 120; height: 40; checked: true; solidSelection: true }
    HnListDelegate {
        objectName: "quiet"; y: 40; width: 120; height: 40; checked: true
        selectionStyle: HnListDelegate.Fill; solidSelection: false
    }
    HnListDelegate {
        objectName: "override"; y: 80; width: 120; height: 40; checked: true
        palette.highlight: "#88442266"; palette.highlightedText: "#ccffcc77"
    }
    GridView {
        x: 120; width: 100; height: 100; cellWidth: 100; cellHeight: 100; clip: true
        model: 2
        delegate: HnThumbnailDelegate {
            width: 100; height: 100; checked: true; showSelectionMarker: true
            thumbnailContent: Rectangle { color: "#cc7722" }
        }
    }
})");
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window && QTest::qWaitForWindowExposed(window));
  QTest::mouseMove(window, QPoint(230, 150));
  const auto tokens = appearanceTokens();
  const auto check = [&](const char* name, const QColor& fill, const QColor& foreground) {
    auto* row = window->findChild<QQuickItem*>(name);
    ASSERT_TRUE(row);
    auto* overlay = row->findChild<QQuickItem*>("hnSelectableDelegateSelectedOverlay");
    ASSERT_TRUE(overlay && overlay->isVisible());
    EXPECT_EQ(overlay->property("color").value<QColor>(), fill);
    EXPECT_EQ(row->property("contentForeground").value<QColor>(), foreground);
  };
  check("solid", tokens.primary, tokens.onPrimary);
  check("quiet", tokens.surfaceSelected, tokens.textPrimary);
  check("override", QColor("#88442266"), QColor("#ccffcc77"));
  const auto frame = window->grabWindow();
  EXPECT_EQ(logicalPixel(frame, window, 1, 60), logicalPixel(frame, window, 60, 60));
  EXPECT_EQ(logicalPixel(frame, window, 170, 50), QColor("#cc7722"));
  EXPECT_EQ(logicalPixel(frame, window, 170, 0), tokens.selectionIndicator);
  EXPECT_NE(logicalPixel(frame, window, 170, 3), logicalPixel(frame, window, 170, 8));
  EXPECT_EQ(logicalPixel(frame, window, 170, 101), logicalPixel(frame, window, 230, 101));
}

TEST_F(QuickPalette, OffscreenRenderingButtonFocusLifecycle) {
  auto root = create(R"(
import QtQuick
import Holonight
Window {
    width: 240; height: 100; visible: true
    property Item decoration
    readonly property bool ignored: decoration ? decoration.Accessible.ignored : false
    Button { objectName: "normal"; width: 100; height: 40; text: "Run" }
    Button {
        objectName: "primary"; x: 120; width: 100; height: 41; highlighted: true
        palette.highlightedText: "#123456"
    }
    Button { objectName: "custom"; y: 52; background: Rectangle { color: "red" } }
    Button { objectName: "empty"; x: 120; y: 52; background: null }
})");
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window && QTest::qWaitForWindowActive(window));
  auto* normal = window->findChild<QQuickControl*>("normal");
  auto* primary = window->findChild<QQuickControl*>("primary");
  ASSERT_TRUE(normal && primary);
  const auto implicitSize = [](QQuickItem* item) { return QSizeF(item->implicitWidth(), item->implicitHeight()); };
  const auto initial = implicitSize(normal);
  const auto visibleRings = [window] {
    return std::ranges::count_if(window->findChildren<QQuickItem*>("hnFocusRing"),
                                 [](QQuickItem* ring) { return ring->isVisible(); });
  };
  EXPECT_EQ(visibleRings(), 0);
  QTest::mouseMove(window, QPoint(50, 20));
  EXPECT_TRUE(normal->isHovered());
  EXPECT_EQ(visibleRings(), 0);
  QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 20));
  EXPECT_EQ(visibleRings(), 0);

  for (int i = 0; i < 12; ++i) {
    const bool forward = i % 2 == 0;
    auto* button = forward ? primary : normal;
    QTest::keyClick(window, forward ? Qt::Key_Tab : Qt::Key_Backtab);
    ASSERT_EQ(window->activeFocusItem(), button);
    auto* background = button->background();
    ASSERT_TRUE(background);
    auto* ring = background->findChild<QQuickItem*>("hnFocusRing");
    ASSERT_TRUE(ring && ring->isVisible());
    const auto frame = window->grabWindow();
    EXPECT_EQ(logicalPixel(frame, window, qRound(button->x()) + 50, 0), appearanceTokens().borderFocus);
    // The bottom inner stroke ends at logical y=40, a physical pixel boundary at both 1x and 1.25x.
    if (forward) {
      EXPECT_EQ(logicalPixel(frame, window, 170, 39), QColor("#123456"));
    }
    EXPECT_EQ(implicitSize(normal), initial);
    EXPECT_FALSE(ring->activeFocusOnTab());
    window->setProperty("decoration", QVariant::fromValue(ring));
    EXPECT_TRUE(window->property("ignored").toBool());
    button->setWidth(104 + i);
    EXPECT_EQ(ring->size(), background->size());
    EXPECT_EQ(ring->mapToItem(background, QPointF()), QPointF());
    EXPECT_EQ(ring->property("radius"), background->property("semanticRadius"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    EXPECT_EQ(visibleRings(), 1);
  }
  normal->setEnabled(false);
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  EXPECT_EQ(visibleRings(), 0);
  EXPECT_EQ(implicitSize(normal), initial);
  for (const auto* name : {"custom", "empty"}) {
    auto* button = window->findChild<QQuickControl*>(name);
    ASSERT_TRUE(button);
    button->forceActiveFocus(Qt::TabFocusReason);
    EXPECT_EQ(window->activeFocusItem(), button);
    EXPECT_EQ(visibleRings(), 0);
  }
}

TEST_F(QuickPalette, OffscreenRenderingFocusedButtonAppearance) {
  const auto path = *HoloNight::Config::resolveAppearancePath().value;
  const auto original = HoloNight::Config::load(path).value->appearance;
  auto root = create(R"(
import QtQuick
import Holonight
Window {
    width: 120; height: 41; visible: true
    Button { objectName: "button"; highlighted: true; anchors.fill: parent }
})");
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window && QTest::qWaitForWindowActive(window));
  auto* button = window->findChild<QQuickControl*>("button");
  ASSERT_TRUE(button);
  button->forceActiveFocus(Qt::TabFocusReason);
  QPointer<QQuickItem> ring = button->findChild<QQuickItem*>("hnFocusRing");
  ASSERT_TRUE(ring);
  const auto radius = ring->property("radius");
  auto changed = original;
  changed.theme.scheme = original.theme.scheme == "holonight-light" ? "holonight-dark" : "holonight-light";
  changed.theme.accent = "yellow";
  changed.shape.style = HoloNight::Config::ShapeStyle::Rounded;
  changed.shape.base_radius = 12;
  for (const auto& appearance : {changed, original}) {
    const auto tokens = Holonight::ThemeResolver::resolve(*Holonight::resolveAppearance(appearance).value);
    EXPECT_TRUE(HoloNight::Config::writeAtomically(appearance, path));
    EXPECT_TRUE(QTest::qWaitFor([&] {
      return ring && ring->property("edgeColor").value<QColor>() == tokens.onPrimary &&
             (ring->property("radius") == radius) == (appearance.theme.scheme == original.theme.scheme);
    }));
    EXPECT_EQ(window->activeFocusItem(), button);
    if (ring) {
      EXPECT_EQ(ring->property("radius"), button->background()->property("semanticRadius"));
    }
    const auto frame = window->grabWindow();
    EXPECT_EQ(logicalPixel(frame, window, 60, 0), tokens.borderFocus);
    EXPECT_EQ(logicalPixel(frame, window, 60, 39), tokens.onPrimary);
  }
}

TEST_F(QuickPalette, ButtonPixelsMatchWidgetInteractionFills) {
  const auto tok = appearanceTokens();
  auto scene = create(R"(
import QtQuick
import Holonight
Window {
    visible: true
    width: 240
    height: 80
    Button { width: 80; height: 40; hoverEnabled: false }
    Button { objectName: "neutral"; x: 80; width: 80; height: 40 }
    Button { x: 160; width: 80; height: 40; down: true }
    Button { y: 40; width: 80; height: 40; highlighted: true }
    Button { objectName: "primary"; x: 80; y: 40; width: 80; height: 40; highlighted: true }
    Button { x: 160; y: 40; width: 80; height: 40; highlighted: true; down: true }
})");
  auto* window = qobject_cast<QQuickWindow*>(scene.get());
  ASSERT_TRUE(window);
  for (const auto* name : {"neutral", "primary"}) {
    auto* control = window->findChild<QQuickControl*>(name);
    ASSERT_TRUE(control);
    control->setHovered(true);
  }
  const auto hover = Holonight::detail::interactionFill(tok.surfaceRaised, tok.textPrimary, false);
  const auto press = Holonight::detail::interactionFill(tok.surfaceRaised, tok.textPrimary, true);
  QImage pixels;
  ASSERT_TRUE(QTest::qWaitFor([&] {
    pixels = window->grabWindow();
    return !pixels.isNull() && logicalPixel(pixels, window, 120, 20) == hover &&
           logicalPixel(pixels, window, 120, 60) == tok.primaryHover;
  }));
  EXPECT_EQ(logicalPixel(pixels, window, 40, 20), tok.surfaceRaised);
  EXPECT_EQ(logicalPixel(pixels, window, 200, 20), press);
  EXPECT_EQ(logicalPixel(pixels, window, 40, 60), tok.primary);
  EXPECT_EQ(logicalPixel(pixels, window, 200, 60), tok.primaryPressed);
}

TEST_F(QuickPalette, DefaultSemanticColorsRemainExact) {
  const auto tokens = appearanceTokens();
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    TextField { objectName: "field" }
    Button { objectName: "button" }
    ToolTip { objectName: "tooltip" }
    ItemDelegate { objectName: "selected"; highlighted: true }
})");
  ASSERT_TRUE(window);
  auto* field = window->findChild<QObject*>("field");
  auto* button = window->findChild<QObject*>("button");
  auto* tooltip = window->findChild<QObject*>("tooltip");
  ASSERT_TRUE(field && button && tooltip);
  auto background = [](QObject* object) {
    return object->property("background").value<QQuickItem*>()->property("color").value<QColor>();
  };
  EXPECT_EQ(background(field), tokens.surface);
  EXPECT_EQ(field->property("color").value<QColor>(), tokens.textPrimary);
  EXPECT_EQ(field->property("placeholderTextColor").value<QColor>(), tokens.textMuted);
  EXPECT_EQ(field->property("selectionColor").value<QColor>(), tokens.primary);
  EXPECT_EQ(field->property("selectedTextColor").value<QColor>(), tokens.onPrimary);
  EXPECT_EQ(background(button), tokens.surfaceRaised);
  EXPECT_EQ(background(tooltip), tokens.surfaceRaised);
  EXPECT_EQ(tooltip->property("contentItem").value<QQuickItem*>()->property("color").value<QColor>(),
            tokens.textPrimary);
  // Semantic resolver outputs include states whose values intentionally differ from palette roles.
  auto* resolver = button->property("controlColors").value<QObject*>();
  ASSERT_TRUE(resolver);
  const auto colors = resolver->property("colors").toMap();
  EXPECT_EQ(colors.value("primaryHover").value<QColor>(), tokens.primaryHover);
  EXPECT_EQ(colors.value("primaryPressed").value<QColor>(), tokens.primaryPressed);
  EXPECT_EQ(colors.value("surfaceHover").value<QColor>(), tokens.surfaceHover);
  EXPECT_EQ(colors.value("surfaceSelected").value<QColor>(), tokens.surfaceSelected);
  EXPECT_EQ(colors.value("surfaceSelectedHover").value<QColor>(), tokens.surfaceSelectedHover);
  EXPECT_EQ(colors.value("borderFocus").value<QColor>(), tokens.borderFocus);
  EXPECT_EQ(colors.value("borderSubtle").value<QColor>(), tokens.borderSubtle);
  field->setProperty("enabled", false);
  EXPECT_EQ(field->property("color").value<QColor>(), tokens.textDisabled);
  EXPECT_EQ(field->property("background").value<QQuickItem*>()->opacity(), 0.5);
}

TEST_F(QuickPalette, CompositesKeepAppearanceWhileStandardControlsFollowApplication) {
  QPalette palette;
  palette.setColor(QPalette::Base, QColor("#010203"));
  palette.setColor(QPalette::Text, QColor("#abcdef"));
  QGuiApplication::setPalette(palette);
  auto window = create(R"(
import QtQuick
import Holonight
import Holonight.Controls
Window {
    TextField { objectName: "standard" }
    HnSearchField { objectName: "composite" }
    HnIconComboBox { objectName: "combo"; model: ["one", "two"] }
})");
  ASSERT_TRUE(window);
  auto* standard = window->findChild<QObject*>("standard");
  auto* composite = window->findChild<QObject*>("composite");
  ASSERT_TRUE(standard && composite);
  QCoreApplication::processEvents();
  EXPECT_EQ(standard->property("color").value<QColor>(), QColor("#abcdef"));
  EXPECT_EQ(composite->property("color").value<QColor>(), appearanceTokens().textPrimary);
  EXPECT_EQ(composite->property("background").value<QQuickItem*>()->property("color").value<QColor>(),
            appearanceTokens().surface);
}

TEST_F(QuickPalette, MenusPopupsAndAttachedScrollBarsInheritPalette) {
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    width: 500; height: 500
    palette.button: "#654321"
    palette.buttonText: "#abcdef"
    ItemDelegate {
        width: 400; height: 400
        palette.base: "#123456"
        palette.button: "#654321"
        palette.buttonText: "#abcdef"
        palette.placeholderText: "#556677"
        Menu { objectName: "menu"; MenuItem { objectName: "menuItem"; text: "one" } }
        ComboBox { objectName: "combo"; model: ["one", "two"] }
        ScrollView {
            objectName: "scrollView"; width: 100; height: 100
            contentWidth: 500; contentHeight: 500
            property var attachedBar: ScrollBar.vertical
        }
    }
})");
  ASSERT_TRUE(window);
  auto* menu = window->findChild<QObject*>("menu");
  auto* item = window->findChild<QObject*>("menuItem");
  auto* combo = window->findChild<QObject*>("combo");
  auto* scroll = window->findChild<QObject*>("scrollView");
  ASSERT_TRUE(menu && item && combo && scroll);
  ASSERT_TRUE(QMetaObject::invokeMethod(menu, "open"));
  auto* popup = combo->property("popup").value<QObject*>();
  ASSERT_TRUE(popup);
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  QCoreApplication::processEvents();
  EXPECT_EQ(menu->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#654321"));
  EXPECT_EQ(item->property("foregroundColor").value<QColor>(), QColor("#abcdef"));
  EXPECT_EQ(popup->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#123456"));
  auto* bar = scroll->property("attachedBar").value<QObject*>();
  ASSERT_TRUE(bar);
  EXPECT_EQ(bar->property("contentItem").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#556677"));
}
}  // namespace

namespace {
TEST_F(QuickPalette, AppearanceReloadKeepsOverridesAndUpdatesUnspecifiedRolesAndComposites) {
  const auto path = *HoloNight::Config::resolveAppearancePath().value;
  auto loaded = HoloNight::Config::load(path);
  ASSERT_TRUE(loaded);
  const auto original = loaded.value->appearance;
  auto window = create(R"(
import QtQuick
import Holonight
import Holonight.Controls
Window {
    TextField {
        objectName: "standard"
        text: "sample"
        persistentSelection: true
        Component.onCompleted: select(1, 4)
    }
    HnSearchField { objectName: "composite" }
    Label { objectName: "newLabel" }
    ToolBar { objectName: "newBar" }
    Popup { objectName: "newPopup" }
})");
  ASSERT_TRUE(window);
  auto* standard = window->findChild<QObject*>("standard");
  auto* composite = window->findChild<QObject*>("composite");
  ASSERT_TRUE(standard && composite);
  ASSERT_TRUE(QMetaObject::invokeMethod(window->findChild<QObject*>("newPopup"), "open"));
  QCoreApplication::processEvents();  // Initialize the GUI-thread style watcher.
  QPalette palette;
  palette.setColor(QPalette::Base, QColor("#010203"));
  QGuiApplication::setPalette(palette);
  const auto mask = QGuiApplication::palette().resolveMask();
  auto changed = original;
  changed.theme.accent = "yellow";
  changed.theme.scheme = original.theme.scheme == "holonight-light" ? "holonight-dark" : "holonight-light";
  const auto expected = Holonight::ThemeResolver::resolve(*Holonight::resolveAppearance(changed).value);
  ASSERT_TRUE(HoloNight::Config::writeAtomically(changed, path));
  EXPECT_TRUE(QTest::qWaitFor(
      [&] {
        return standard->property("color").value<QColor>() == expected.textPrimary &&
               composite->property("background").value<QQuickItem*>()->property("color").value<QColor>() ==
                   expected.surface;
      },
      3000));
  EXPECT_TRUE(window->findChild<QObject*>("newPopup")->property("visible").toBool());
  EXPECT_EQ(standard->property("selectedText").toString(), QStringLiteral("amp"));
  EXPECT_EQ(standard->property("cursorPosition").toInt(), 4);
  EXPECT_EQ(standard->property("selectionColor").value<QColor>(), expected.primary);
  EXPECT_EQ(standard->property("selectedTextColor").value<QColor>(), expected.onPrimary);
  EXPECT_EQ(standard->property("background").value<QQuickItem*>()->property("color").value<QColor>(),
            QColor("#010203"));
  EXPECT_EQ(window->findChild<QObject*>("newLabel")->property("color").value<QColor>(), expected.textPrimary);
  for (const char* name : {"newBar", "newPopup"}) {
    EXPECT_EQ(window->findChild<QObject*>(name)
                  ->property("background")
                  .value<QQuickItem*>()
                  ->property("color")
                  .value<QColor>(),
              expected.surfaceRaised);
  }
  EXPECT_EQ(QGuiApplication::palette().resolveMask(), mask);
  EXPECT_EQ(QGuiApplication::palette().color(QPalette::Base), QColor("#010203"));
  ASSERT_TRUE(HoloNight::Config::writeAtomically(original, path));
  const auto restored = Holonight::ThemeResolver::resolve(*Holonight::resolveAppearance(original).value);
  EXPECT_TRUE(
      QTest::qWaitFor([&] { return standard->property("color").value<QColor>() == restored.textPrimary; }, 3000));
}
}  // namespace

namespace {
TEST_F(QuickPalette, ExplicitDisabledColorsEqualToDefaultsAreNotDimmedAgain) {
  const auto tokens = appearanceTokens();
  QPalette palette;
  palette.setColor(QPalette::Disabled, QPalette::Base, tokens.surface);
  palette.setColor(QPalette::Disabled, QPalette::Text, tokens.textDisabled);
  QGuiApplication::setPalette(palette);
  auto window =
      create("import QtQuick; import Holonight; Window { TextField { objectName: 'field'; enabled: false } }");
  ASSERT_TRUE(window);
  QCoreApplication::processEvents();
  auto* field = window->findChild<QObject*>("field");
  ASSERT_TRUE(field);
  EXPECT_EQ(field->property("color").value<QColor>(), tokens.textDisabled);
  EXPECT_EQ(field->property("background").value<QQuickItem*>()->opacity(), 1.0);
}

TEST_F(QuickPalette, EveryStandardControlAcceptsWindowPaletteWithoutQmlErrors) {
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    palette.base: "#201020"
    palette.button: "#302030"
    palette.text: "#fedcba"
    palette.windowText: "#abcdef"
    palette.buttonText: "#f0e0d0"
    palette.highlight: "#774499"
    Button {} CheckBox {} ComboBox { model: ["one", "two"] } ItemDelegate {}
    Menu { MenuItem {} } ProgressBar {} RadioButton {} ScrollBar {} ScrollView {}
    Slider {} SpinBox {} Switch {} TabBar { TabButton {} } TextArea {} TextField {} ToolTip {}
})");
  ASSERT_TRUE(window);
}
}  // namespace

namespace {
TEST_F(QuickPalette, OffscreenRenderingUsesHoverPressedSelectedAndDisabledPaletteColors) {
  auto object = create(R"(
import QtQuick
import Holonight
Window {
    width: 240; height: 60; visible: true; color: "white"
    palette.base: "blue"
    palette.button: "black"
    palette.buttonText: "white"
    palette.highlight: "red"
    palette.highlightedText: "white"
    palette.disabled.button: "#336699"
    Button { objectName: "hover"; width: 50; height: 50 }
    Button { x: 60; width: 50; height: 50; highlighted: true; down: true }
    ItemDelegate { x: 120; width: 50; height: 50; highlighted: true }
    Button { x: 180; width: 50; height: 50; enabled: false }
})");
  ASSERT_TRUE(object);
  auto* window = qobject_cast<QQuickWindow*>(object.get());
  ASSERT_TRUE(window);
  auto* hover = window->findChild<QQuickControl*>("hover");
  ASSERT_TRUE(hover);
  // Set an isolated control state directly; no mouse, focus or desktop automation.
  hover->setHovered(true);
  QImage rendered;
  EXPECT_TRUE(QTest::qWaitFor(
      [&] {
        rendered = window->grabWindow();
        return !rendered.isNull() && logicalPixel(rendered, window, 25, 25) == QColor("#1a1a1a");
      },
      2000));
  ASSERT_FALSE(rendered.isNull());
  EXPECT_EQ(rendered.size(), QSize(qRound(window->width() * window->devicePixelRatio()),
                                   qRound(window->height() * window->devicePixelRatio())));
  EXPECT_EQ(logicalPixel(rendered, window, 85, 25), QColor("#cc0033"));
  EXPECT_EQ(logicalPixel(rendered, window, 145, 25), QColor(Qt::red));
  EXPECT_EQ(logicalPixel(rendered, window, 205, 25), QColor("#336699"));
}
}  // namespace

namespace {
TEST_F(QuickPalette, ActiveGroupAndNestedPopupOverridesRemainLocal) {
  auto field = create(R"(
import QtQuick
import Holonight
TextField { palette.active.text: "#123456"; palette.inactive.text: "#abcdef" }
)");
  ASSERT_TRUE(field);
  EXPECT_EQ(field->property("color").value<QColor>(), QColor("#123456"));
  auto window = create(R"(
import QtQuick
import Holonight
Window {
    width: 500; height: 500
    ComboBox {
        objectName: "combo"; model: ["one", "two"]
        palette.base: "#123456"
        popup.palette.base: "#654321"
        function resetPopupBase() { popup.palette.base = undefined }
    }
}
)");
  ASSERT_TRUE(window);
  auto* combo = window->findChild<QObject*>("combo");
  ASSERT_TRUE(combo);
  auto* popup = combo->property("popup").value<QObject*>();
  ASSERT_TRUE(popup);
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  QCoreApplication::processEvents();
  EXPECT_EQ(combo->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#123456"));
  EXPECT_EQ(popup->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#654321"));
  ASSERT_TRUE(combo->property("palette").value<QObject*>()->setProperty("base", QColor("#102030")));
  EXPECT_EQ(combo->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#102030"));
  EXPECT_EQ(popup->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#654321"));
  ASSERT_TRUE(QMetaObject::invokeMethod(combo, "resetPopupBase"));
  EXPECT_EQ(popup->property("background").value<QQuickItem*>()->property("color").value<QColor>(), QColor("#102030"));
}
}  // namespace

namespace {
TEST_F(QuickPalette, WindowLabelAndToolbarDefaultsAndOverrides) {
  auto window = create(R"(
import QtQuick
import Holonight
ApplicationWindow {
    width: 400; height: 300
    header: ToolBar { objectName: "toolbar"; Label { text: "Header" } }
    footer: ToolBar { objectName: "footer" }
    Label { objectName: "label"; text: "A long label with a link" }
    Label { objectName: "override"; palette.windowText: "transparent"
        function resetText() { palette.windowText = undefined } }
    ToolButton { objectName: "tool"; text: "Action" }
    ToolSeparator { objectName: "vertical" }
    ToolSeparator { objectName: "horizontal"; orientation: Qt.Horizontal }
    MenuSeparator { objectName: "separator" }
})");
  ASSERT_TRUE(window);
  const auto tokens = appearanceTokens();
  EXPECT_EQ(window->property("color").value<QColor>(), tokens.background);
  auto* label = window->findChild<QObject*>("label");
  auto* local = window->findChild<QObject*>("override");
  auto* tool = window->findChild<QObject*>("tool");
  ASSERT_TRUE(label && local && tool);
  EXPECT_EQ(label->property("color").value<QColor>(), tokens.textPrimary);
  EXPECT_EQ(label->property("linkColor").value<QColor>(), Holonight::buildPalette(tokens).color(QPalette::Link));
  EXPECT_EQ(local->property("color").value<QColor>(), QColor(Qt::transparent));
  for (const char* name : {"toolbar", "footer"}) {
    auto* bar = window->findChild<QObject*>(name);
    ASSERT_TRUE(bar);
    EXPECT_EQ(bar->property("background").value<QQuickItem*>()->property("color").value<QColor>(),
              tokens.surfaceRaised);
    EXPECT_GT(bar->property("implicitHeight").toReal(), 0);
  }
  for (const char* name : {"vertical", "horizontal", "separator"}) {
    auto* separator = window->findChild<QObject*>(name);
    ASSERT_TRUE(separator);
    EXPECT_EQ(separator->property("contentItem").value<QQuickItem*>()->property("color").value<QColor>(),
              tokens.borderSubtle);
  }
  auto* vertical = window->findChild<QObject*>("vertical");
  auto* horizontal = window->findChild<QObject*>("horizontal");
  EXPECT_EQ(vertical->property("implicitWidth"), horizontal->property("implicitHeight"));
  EXPECT_EQ(vertical->property("implicitHeight"), horizontal->property("implicitWidth"));
  auto* separator = window->findChild<QObject*>("separator");
  EXPECT_EQ(separator->property("implicitWidth").toReal(), 180);
  separator->setProperty("padding", 10);
  EXPECT_EQ(separator->property("implicitWidth").toReal(), 196);
  auto* background = tool->property("background").value<QQuickItem*>();
  EXPECT_EQ(background->property("color").value<QColor>(), QColor(Qt::transparent));
  tool->setProperty("checked", true);
  EXPECT_EQ(background->property("color").value<QColor>(), tokens.surfaceSelected);
  tool->setProperty("highlighted", true);
  EXPECT_EQ(background->property("color").value<QColor>(), tokens.primary);
  QPalette palette;
  palette.setColor(QPalette::Window, QColor("#123456"));
  palette.setColor(QPalette::WindowText, QColor("#abcdef"));
  palette.setColor(QPalette::Link, QColor("#80553377"));
  QGuiApplication::setPalette(palette);
  QCoreApplication::processEvents();
  EXPECT_EQ(window->property("color").value<QColor>(), QColor("#123456"));
  EXPECT_EQ(label->property("color").value<QColor>(), QColor("#abcdef"));
  EXPECT_EQ(label->property("linkColor").value<QColor>(), QColor("#80553377"));
  EXPECT_EQ(local->property("color").value<QColor>(), QColor(Qt::transparent));
  ASSERT_TRUE(QMetaObject::invokeMethod(local, "resetText"));
  EXPECT_EQ(local->property("color").value<QColor>(), QColor("#abcdef"));
}
}  // namespace

namespace {
TEST_F(QuickPalette, PopupAndMenuBarDefaultsSizingAndLifecycle) {
  auto window = create(R"(
import QtQuick
import Holonight
ApplicationWindow {
    width: 400; height: 300
    menuBar: MenuBar {
        objectName: "bar"
        Menu { title: "File"; MenuItem { text: "Open" } }
        Menu { title: "Edit" }
        property var first: itemAt(0)
        property var second: itemAt(1)
    }
    ItemDelegate {
        palette.button: "#123456"
        Popup { objectName: "popup"; contentItem: Item { implicitWidth: 73; implicitHeight: 41 } }
        Popup { objectName: "local"; palette.button: "transparent"; padding: 0
            contentItem: Item { implicitWidth: 23; implicitHeight: 17 }
            function resetButton() { palette.button = undefined }
        }
    }
})");
  ASSERT_TRUE(window);
  const auto tokens = appearanceTokens();
  auto* popup = window->findChild<QObject*>("popup");
  auto* local = window->findChild<QObject*>("local");
  auto* bar = window->findChild<QObject*>("bar");
  ASSERT_TRUE(popup && local && bar);
  auto background = [](QObject* item) { return item->property("background").value<QQuickItem*>(); };
  EXPECT_EQ(background(popup)->property("color").value<QColor>(), tokens.surfaceRaised);
  EXPECT_EQ(background(bar)->property("color").value<QColor>(), tokens.surfaceRaised);
  EXPECT_EQ(popup->property("implicitWidth").toReal(), 97);
  EXPECT_EQ(popup->property("implicitHeight").toReal(), 65);
  EXPECT_EQ(local->property("implicitWidth").toReal(), 23);
  EXPECT_EQ(local->property("implicitHeight").toReal(), 17);
  EXPECT_EQ(background(local)->property("color").value<QColor>(), QColor(Qt::transparent));
  auto* first = bar->property("first").value<QObject*>();
  auto* second = bar->property("second").value<QObject*>();
  ASSERT_TRUE(first && second);
  EXPECT_EQ(first->property("text").toString(), "File");
  EXPECT_EQ(second->property("text").toString(), "Edit");
  EXPECT_EQ(background(first)->property("color").value<QColor>(), QColor(Qt::transparent));
  first->setProperty("highlighted", true);
  EXPECT_EQ(background(first)->property("color").value<QColor>(), tokens.primary);
  first->setProperty("down", true);
  EXPECT_EQ(background(first)->property("color").value<QColor>(), tokens.primaryPressed);
  auto* palette = window->property("palette").value<QObject*>();
  ASSERT_TRUE(palette);
  ASSERT_TRUE(palette->setProperty("button", QColor("#654321")));
  EXPECT_EQ(background(popup)->property("color").value<QColor>(), QColor("#654321"));
  EXPECT_EQ(background(local)->property("color").value<QColor>(), QColor(Qt::transparent));
  ASSERT_TRUE(QMetaObject::invokeMethod(local, "resetButton"));
  EXPECT_EQ(background(local)->property("color").value<QColor>(), QColor("#654321"));
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  EXPECT_TRUE(popup->property("visible").toBool());
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "close"));
  EXPECT_FALSE(popup->property("visible").toBool());
}
}  // namespace

namespace {
TEST_F(QuickPalette, NewControlGroupsPreserveExplicitColorsAndVisualReplacements) {
  for (const auto* type :
       {"Label", "ToolButton", "ToolBar", "ToolSeparator", "MenuSeparator", "Popup", "MenuBar", "MenuBarItem"}) {
    SCOPED_TRACE(type);
    auto control = create(QByteArray("import QtQuick; import Holonight; ") + type + R"( {
        palette.active.windowText: "#112233"; palette.disabled.windowText: "#80445566"
        palette.active.buttonText: "#112233"; palette.disabled.buttonText: "#80445566"
        palette.active.button: "#334455"; palette.disabled.button: "#80667788"
        palette.active.link: "#123456"; palette.disabled.link: "transparent"
    })");
    ASSERT_TRUE(control);
    if (QByteArray(type) == "Label") {
      EXPECT_EQ(control->property("color").value<QColor>(), QColor("#112233"));
      control->setProperty("enabled", false);
      EXPECT_EQ(control->property("color").value<QColor>(), QColor("#80445566"));
      EXPECT_EQ(control->property("linkColor").value<QColor>(), QColor(Qt::transparent));
    } else if (QByteArray(type) == "ToolButton" || QByteArray(type) == "MenuBarItem") {
      control->setProperty("down", true);
      control->setProperty("enabled", false);
      auto* background = control->property("background").value<QQuickItem*>();
      EXPECT_EQ(background->property("color").value<QColor>(), QColor("#80667788"));
      EXPECT_EQ(background->opacity(), 1.0);
      EXPECT_EQ(control->property("contentItem").value<QQuickItem*>()->property("color").value<QColor>(),
                QColor("#80445566"));
    } else if (QByteArray(type) != "ToolSeparator" && QByteArray(type) != "MenuSeparator") {
      control->setProperty("enabled", false);
      EXPECT_EQ(control->property("background").value<QQuickItem*>()->property("color").value<QColor>(),
                QColor("#80667788"));
    }
  }
  auto window = create(R"(
import QtQuick
import Holonight
ApplicationWindow {
    width: 400; height: 300
    header: ToolBar { objectName: "header"; height: 35 }
    footer: ToolBar { objectName: "footer"; height: 27 }
    Label { objectName: "label"; width: 40; wrapMode: Text.WordWrap; text: "A long label that wraps onto several lines" }
    ToolButton { objectName: "custom"; padding: 0; background: null
        contentItem: Item { implicitWidth: 71; implicitHeight: 53 } }
    ToolButton { objectName: "icon"; display: AbstractButton.IconOnly; text: "Ignored long text"
        icon.source: "qrc:/qt/qml/Holonight/Controls/assets/search.svg" }
    ToolButton { objectName: "text"; display: AbstractButton.TextOnly; text: "A much longer action label" }
    ToolButton { objectName: "mirror"; LayoutMirroring.enabled: true; text: "Mirrored" }
    MenuBar { objectName: "bar"; LayoutMirroring.enabled: true
        Menu { title: "File" } Menu { title: "Edit" }
        property var first: itemAt(0); property var second: itemAt(1) }
})");
  ASSERT_TRUE(window);
  QCoreApplication::processEvents();
  auto* custom = window->findChild<QObject*>("custom");
  EXPECT_EQ(custom->property("implicitWidth").toReal(), 71);
  EXPECT_EQ(custom->property("implicitHeight").toReal(), 53);
  auto* label = window->findChild<QObject*>("label");
  EXPECT_GT(label->property("implicitHeight").toReal(), 40);
  EXPECT_LT(window->findChild<QObject*>("icon")->property("implicitWidth").toReal(),
            window->findChild<QObject*>("text")->property("implicitWidth").toReal());
  auto* mirror = window->findChild<QObject*>("mirror");
  EXPECT_TRUE(mirror->property("contentItem").value<QQuickItem*>()->property("mirrored").toBool());
  auto* bar = window->findChild<QObject*>("bar");
  EXPECT_GT(bar->property("first").value<QObject*>()->property("x").toReal(),
            bar->property("second").value<QObject*>()->property("x").toReal());
  auto* content = window->property("contentItem").value<QQuickItem*>();
  EXPECT_EQ(content->y(), 35);
  EXPECT_EQ(content->height(), 300 - 35 - 27);
}

TEST_F(QuickPalette, NewButtonStatesRenderEffectivePaletteAndFocusBorder) {
  auto object = create(R"(
import QtQuick
import Holonight
ApplicationWindow {
    width: 360; height: 60; visible: true; color: "white"
    palette.base: "blue"; palette.button: "black"; palette.buttonText: "white"
    palette.highlight: "red"; palette.highlightedText: "white"
    palette.disabled.highlight: "#336699"
    ToolButton { width: 50; height: 50 }
    ToolButton { objectName: "hover"; x: 60; width: 50; height: 50 }
    ToolButton { x: 120; width: 50; height: 50; checked: true }
    ToolButton { x: 180; width: 50; height: 50; highlighted: true; down: true }
    MenuBarItem { x: 240; width: 50; height: 50; highlighted: true; enabled: false }
    MenuBarItem { objectName: "focus"; x: 300; width: 50; height: 50 }
})");
  ASSERT_TRUE(object);
  auto* window = qobject_cast<QQuickWindow*>(object.get());
  window->findChild<QQuickControl*>("hover")->setHovered(true);
  QImage rendered;
  ASSERT_TRUE(QTest::qWaitFor(
      [&] {
        rendered = window->grabWindow();
        return !rendered.isNull() && logicalPixel(rendered, window, 85, 25) == QColor("#1a1a1a");
      },
      2000));
  EXPECT_EQ(logicalPixel(rendered, window, 25, 25), QColor(Qt::white));
  EXPECT_EQ(logicalPixel(rendered, window, 145, 25), QColor("#1f00e0"));
  EXPECT_EQ(logicalPixel(rendered, window, 205, 25), QColor("#cc0033"));
  EXPECT_EQ(logicalPixel(rendered, window, 265, 25), QColor("#336699"));
  // Inspect the live border binding without assigning focus to any window/control.
  auto* background = window->findChild<QObject*>("focus")->property("background").value<QQuickItem*>();
  auto* ring = background->findChild<QQuickItem*>("hnFocusRing");
  ASSERT_TRUE(ring);
  auto* border = ring->property("border").value<QObject*>();
  ASSERT_TRUE(border);
  EXPECT_EQ(border->property("color").value<QColor>(), appearanceTokens().borderFocus);
  EXPECT_FALSE(ring->isVisible());
}
}  // namespace

namespace {
TEST_F(QuickPalette, PopupOverlayComponentsMultiplyEffectiveShadowAlpha) {
  auto window = create(R"(
import QtQuick
import QtQuick.Templates as T
import Holonight
ApplicationWindow {
    palette.shadow: "#80663399"
    Popup {
        objectName: "popup"
        property var modalComponent: T.Overlay.modal
        property var modelessComponent: T.Overlay.modeless
        Label { objectName: "contentLabel"; text: "Popup content" }
    }
})");
  ASSERT_TRUE(window);
  auto* popup = window->findChild<QObject*>("popup");
  ASSERT_TRUE(popup);
  for (const auto& entry : {std::pair{"modalComponent", 0.5}, std::pair{"modelessComponent", 0.12}}) {
    auto* component = popup->property(entry.first).value<QQmlComponent*>();
    ASSERT_TRUE(component);
    std::unique_ptr<QObject> overlay(component->create(component->creationContext()));
    ASSERT_TRUE(overlay) << component->errorString().toStdString();
    auto color = overlay->property("color").value<QColor>();
    EXPECT_EQ(color.red(), 0x66);
    EXPECT_EQ(color.green(), 0x33);
    EXPECT_EQ(color.blue(), 0x99);
    EXPECT_NEAR(color.alphaF(), 128.0 / 255 * entry.second, 0.00002);
    popup->property("palette").value<QObject*>()->setProperty("shadow", QColor(Qt::transparent));
    EXPECT_EQ(overlay->property("color").value<QColor>().alpha(), 0);
    popup->property("palette").value<QObject*>()->setProperty("shadow", QColor("#80663399"));
  }
  EXPECT_EQ(window->findChild<QObject*>("contentLabel")->property("color").value<QColor>(),
            appearanceTokens().textPrimary);
}
}  // namespace

TEST_F(QuickPalette, SemanticIconsFollowApplicationControlSelectionAndAlphaUpdates) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
  QTemporaryDir directory;
  QFile svg(directory.filePath("roles.svg"));
  ASSERT_TRUE(svg.open(QIODevice::WriteOnly));
  svg.write(R"(<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'>
    <style id='current-color-scheme'>.ColorScheme-Text{color:#111111}
      .ColorScheme-Accent{color:#222222}</style>
    <rect class='ColorScheme-Text' fill='currentColor' width='16' height='32'/>
    <rect class='ColorScheme-Accent' fill='currentColor' x='16' width='16' height='32'/>
    </svg>)");
  svg.close();
  const QByteArray source = QUrl::fromLocalFile(svg.fileName()).toString().toUtf8();
  auto object = create(R"(
    import QtQuick
    import QtQuick.Controls as C
    import Holonight.Core
    Window {
      width: 100; height: 100; visible: true; color: "black"
      C.Control { id: owner; objectName: "owner"
        HnIcon { id: icon; objectName: "icon"; source: ")" +
                       source + R"("; size: 32; paletteContext: owner.palette }
      }
      function selectIcon(value) { icon.iconState = value }
      function controlAccent(value) { owner.palette.accent = value }
    })");
  ASSERT_TRUE(object);
  auto* window = qobject_cast<QQuickWindow*>(object.get());
  ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  auto* icon = object->findChild<QObject*>("icon");
  ASSERT_TRUE(icon);
  auto pixel = [&](int pixel_x) {
    return logicalPixel(window->grabWindow(), window, pixel_x * icon->property("size").toInt() / 32, 8);
  };
  for (const auto background : {QColor(Qt::black), QColor(Qt::white)}) {
    QPalette palette;
    palette.setColor(QPalette::WindowText, QColor("#dddddd"));
    palette.setColor(QPalette::Window, background);
    palette.setColor(QPalette::Highlight, Qt::blue);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Disabled, QPalette::WindowText, Qt::gray);
    palette.setColor(QPalette::Disabled, QPalette::Accent, QColor("#003399"));
    for (const auto accent : {QColor(Qt::cyan), QColor(Qt::yellow), QColor(Qt::cyan)}) {
      palette.setColor(QPalette::Active, QPalette::Accent, accent);
      QGuiApplication::setPalette(palette);
      ASSERT_TRUE(QTest::qWaitFor([&] { return pixel(24) == accent; }));
      EXPECT_EQ(pixel(8), QColor("#dddddd"));
      ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "selectIcon", Q_ARG(QVariant, 4)));
      ASSERT_TRUE(QTest::qWaitFor([&] { return pixel(8) == Qt::white; }));
      EXPECT_NE(pixel(24), pixel(8));
      ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "selectIcon", Q_ARG(QVariant, 2)));
      ASSERT_TRUE(QTest::qWaitFor([&] { return pixel(8) == Qt::gray && pixel(24) == QColor("#003399"); }));
      ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "selectIcon", Q_ARG(QVariant, 0)));
      ASSERT_TRUE(QTest::qWaitFor([&] { return pixel(24) == accent && pixel(8) == QColor("#dddddd"); }));
    }
  }
  ASSERT_TRUE(icon->setProperty("size", 24));
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "controlAccent", Q_ARG(QVariant, QColor(Qt::red))));
  ASSERT_TRUE(QTest::qWaitFor([&] { return pixel(24) == Qt::red; }));
  const auto old_url = icon->property("_renderSource").toUrl();
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "controlAccent", Q_ARG(QVariant, QColor(255, 0, 0, 128))));
  ASSERT_TRUE(QTest::qWaitFor([&] { return pixel(24).red() >= 127 && pixel(24).red() <= 129; }));
  EXPECT_NE(icon->property("_renderSource").toUrl(), old_url);
#endif
}

TEST_F(QuickPalette, SharedWindowsRequestRgb8AndPreserveFormat) {
  const auto savedFormat = QSurfaceFormat::defaultFormat();
  for (const int bits : {5, 10}) {
    auto requested = savedFormat;
    requested.setRedBufferSize(bits);
    requested.setGreenBufferSize(bits == 5 ? 6 : bits);
    requested.setBlueBufferSize(bits);
    requested.setAlphaBufferSize(8);
    requested.setDepthBufferSize(24);
    requested.setStencilBufferSize(8);
    requested.setSamples(4);
    QSurfaceFormat::setDefaultFormat(requested);
    const QQuickWindow baseline;
    for (const auto& source : {
             QByteArray("import QtQuick; import Holonight.Controls; HnApplicationWindow {}"),
             QByteArray("import QtQuick; import QtQuick.Controls as C; C.ApplicationWindow {}"),
         }) {
      auto object = create(source);
      auto* window = qobject_cast<QQuickWindow*>(object.get());
      EXPECT_NE(window, nullptr);
      if (window == nullptr) {
        continue;
      }
      auto expected = baseline.requestedFormat();
      expected.setRedBufferSize(qMax(bits, 8));
      expected.setGreenBufferSize(qMax(bits == 5 ? 6 : bits, 8));
      expected.setBlueBufferSize(qMax(bits, 8));
      EXPECT_EQ(window->requestedFormat(), expected);
    }
  }
  QSurfaceFormat::setDefaultFormat(savedFormat);
}

TEST_F(QuickPalette, SharedWindowsRenderExactCanvas) {
  for (const auto& source : {
           QByteArray("import QtQuick; import Holonight.Controls; HnApplicationWindow { width: 400; height: 240 }"),
           QByteArray("import QtQuick; import QtQuick.Controls as C; C.ApplicationWindow { width: 400; height: 240 }"),
       }) {
    auto object = create(source);
    auto* window = qobject_cast<QQuickWindow*>(object.get());
    ASSERT_NE(window, nullptr);
    window->show();
    ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
    QImage image;
    ASSERT_TRUE(QTest::qWaitFor(
        [&] {
          image = window->grabWindow();
          return !image.isNull();
        },
        600));
    ASSERT_FALSE(image.isNull());
    EXPECT_EQ(logicalPixel(image, window, 200, 120), window->color());
  }
}
