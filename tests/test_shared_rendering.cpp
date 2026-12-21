// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "frame_wait.h"

#include <QFile>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlIncubationController>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QtQuick/private/qquickimage_p.h>

#include <algorithm>
#include <atomic>
#include <gtest/gtest.h>
#include <memory>

namespace {
class SharedRendering : public testing::Test {
 protected:
  // GTest-derived tests intentionally share protected fixture state.
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QQmlEngine engine;
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QTemporaryDir icons;
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QString old_theme = QIcon::themeName();
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QStringList old_paths = QIcon::themeSearchPaths();
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  std::unique_ptr<QObject> root;
  // NOLINTNEXTLINE(cppcoreguidelines-non-private-member-variables-in-classes)
  QQuickWindow* window = nullptr;

  void SetUp() override {
    engine.addImportPath(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)));
    ASSERT_TRUE(icons.isValid());
    ASSERT_TRUE(QDir(icons.path()).mkpath("uqc207-parent/16x16/actions"));
    ASSERT_TRUE(QDir(icons.path()).mkpath("uqc207"));
    QFile childIndex(icons.filePath("uqc207/index.theme"));
    ASSERT_TRUE(childIndex.open(QIODevice::WriteOnly));
    childIndex.write("[Icon Theme]\nName=uqc207\nInherits=missing,uqc207-parent\n");
    childIndex.close();
    QFile index(icons.filePath("uqc207-parent/index.theme"));
    ASSERT_TRUE(index.open(QIODevice::WriteOnly));
    index.write(
        "[Icon Theme]\nName=uqc207\nDirectories=16x16/actions\n"
        "[16x16/actions]\nSize=16\nType=Fixed\nContext=Actions\n");
    index.close();
    QFile svg(icons.filePath("uqc207-parent/16x16/actions/uqc207-configure.svg"));
    ASSERT_TRUE(svg.open(QIODevice::WriteOnly));
    svg.write(
        "<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
        "<path fill='#ffffff' d='M2 2h12v12H2z'/></svg>");
    svg.close();
    QIcon::setThemeSearchPaths({icons.path()});
    QIcon::setThemeName("uqc207");
  }
  void TearDown() override {
    root.reset();
    QIcon::setThemeName(old_theme);
    QIcon::setThemeSearchPaths(old_paths);
  }
  void create(const QByteArray& body) {
    QQmlComponent component(&engine);
    component.setData(
        "import QtQuick\nimport QtQuick.Controls as C\nimport QtQuick.Layouts\n"
        "Window { width: 480; height: 400; visible: true; " +
            body + "}",
        QUrl());
    root.reset(component.create());
    ASSERT_TRUE(root) << component.errorString().toStdString();
    window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_TRUE(window);
    ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  }
  QQuickItem* visualItem(QQuickItem* parent, const char* name) {
    if (parent->objectName() == QLatin1String(name)) {
      return parent;
    }
    for (auto* child : parent->childItems()) {
      if (auto* found = visualItem(child, name)) {
        return found;
      }
    }
    return nullptr;
  }
  QQuickItem* item(const char* name) { return visualItem(window->contentItem(), name); }
  bool hasRenderedIcon(QQuickItem* parent) {
    if (auto* image = qobject_cast<QQuickImage*>(parent);
        image != nullptr && (image->isVisible() && image->status() == QQuickImage::Ready)) {
      return true;
    }

    return std::ranges::any_of(parent->childItems(), [this](QQuickItem* child) { return hasRenderedIcon(child); });
  }
  QColor backgroundPixel(QQuickItem* item) {
    const auto point = item->mapToScene(QPointF(4, item->height() / 2));
    const auto image = window->grabWindow();
    return image.pixelColor(qRound(point.x() * window->devicePixelRatio()),
                            qRound(point.y() * window->devicePixelRatio()));
  }
};

TEST_F(SharedRendering, ComboPopupLabelsStayVerticallyCentered) {
  if (qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == QStringLiteral("Fusion")) {
    GTEST_SKIP() << "Provider delegate label geometry";
  }
  create(R"(
    C.ComboBox {
      id: combo; objectName: "combo"; x: 24; y: 24; width: 240
      property bool mirror: false
      LayoutMirroring.enabled: mirror
      LayoutMirroring.childrenInherit: true
      model: ["Open-Meteo", "OpenWeatherMap"]
    }
  )");
  auto* combo = item("combo");
  ASSERT_TRUE(combo);
  auto* popup = combo->property("popup").value<QObject*>();
  ASSERT_TRUE(popup);
  for (bool mirrored : {false, true}) {
    ASSERT_TRUE(combo->setProperty("mirror", mirrored));
    ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return popup->property("opened").toBool(); }));
    auto* label = item("hnItemDelegateLabel");
    ASSERT_TRUE(label);
    auto* delegate = label->parentItem()->parentItem();
    ASSERT_TRUE(delegate);
    EXPECT_NEAR(delegate->height(), combo->property("delegateHeight").toReal(), 0.01);
    EXPECT_TRUE(QTest::qWaitFor([&] {
      const qreal center = label->mapToItem(delegate, QPointF(0, label->height() / 2)).y();
      return qAbs(center - delegate->height() / 2) < 0.1;
    })) << "Popup text must be centered within its fixed-height row";
    ASSERT_TRUE(QMetaObject::invokeMethod(popup, "close"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !popup->property("visible").toBool(); }));
  }
}

TEST_F(SharedRendering, ActionNamedAndUrlIconsRenderInMenuAndNavigation) {
  create(R"(
    property string iconName: "uqc207-configure"
    property url iconUrl: ""
    C.Action { id: action; text: "Configure"; icon.name: iconName; icon.source: iconUrl }
    C.ItemDelegate { objectName: "navigation"; action: action; width: 220 }
    C.MenuItem { objectName: "entry"; y: 50; action: action; width: 220 }
  )");
  ASSERT_TRUE(root);
  for (const char* name : {"navigation", "entry"}) {
    ASSERT_TRUE(item(name));
    EXPECT_TRUE(QTest::qWaitFor([&] { return hasRenderedIcon(item(name)); })) << name;
  }
  root->setProperty("iconName", "");
  root->setProperty("iconUrl", QUrl::fromLocalFile(icons.filePath("uqc207-parent/16x16/actions/uqc207-configure.svg")));
  for (const char* name : {"navigation", "entry"}) {
    EXPECT_TRUE(QTest::qWaitFor([&] { return hasRenderedIcon(item(name)); })) << name;
  }
}

TEST_F(SharedRendering, ListCurrentRowDoesNotImplySelectionWithReplacedContent) {
  create(R"(
    ListView {
      id: list; objectName: "list"; width: 300; height: 250; model: 3; reuseItems: true
      delegate: C.ItemDelegate {
        required property int index
        objectName: "row" + index; width: list.width; height: 45
        contentItem: RowLayout {
          C.Label { text: "Shortcut"; Layout.fillWidth: true }
          C.Button { text: "Assign"; activeFocusOnTab: true }
        }
      }
    }
  )");
  ASSERT_TRUE(root);
  ASSERT_TRUE(QTest::qWaitFor([&] { return item("row0") && item("row1"); }));
  window->contentItem()->forceActiveFocus(Qt::OtherFocusReason);
  QTest::mouseMove(window, QPoint(450, 350));
  EXPECT_EQ(backgroundPixel(item("row0")), backgroundPixel(item("row1")));
  item("list")->setProperty("currentIndex", 1);
  EXPECT_EQ(backgroundPixel(item("row0")), backgroundPixel(item("row1")));
  item("row1")->setProperty("highlighted", true);
  EXPECT_TRUE(QTest::qWaitFor([&] { return backgroundPixel(item("row0")) != backgroundPixel(item("row1")); }));
  item("row1")->setProperty("highlighted", false);
  EXPECT_TRUE(QTest::qWaitFor([&] { return backgroundPixel(item("row0")) == backgroundPixel(item("row1")); }));
  item("row1")->setProperty("checkable", true);
  item("row1")->setProperty("checked", true);
  if (qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == "Holonight") {
    EXPECT_TRUE(QTest::qWaitFor([&] { return backgroundPixel(item("row0")) != backgroundPixel(item("row1")); }));
  }
  item("row1")->forceActiveFocus(Qt::TabFocusReason);
  EXPECT_TRUE(item("row1")->property("visualFocus").toBool());
  QTest::keyClick(window, Qt::Key_Space);
  EXPECT_FALSE(item("row1")->property("checked").toBool());
}

TEST_F(SharedRendering, MenuIconColumnTracksVisibleItemsAndMirroring) {
  if (qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") != "Holonight") {
    GTEST_SKIP() << "Conditional menu spacing is the HoloNight convention.";
  }
  create(R"(
    property bool mirror: false
    property string iconName: ""
    property bool showIcon: true
    C.Menu {
      id: menu; objectName: "menu"; width: 260
      C.MenuItem { objectName: "plain"; text: "Plain"; LayoutMirroring.enabled: mirror }
      C.MenuItem { objectName: "icon"; text: "Icon"; icon.name: iconName; visible: showIcon;
                   LayoutMirroring.enabled: mirror }
    }
    Component { id: entry; C.MenuItem { text: "Inserted"; icon.name: "uqc207-configure" } }
    property var inserted: null
    function insertIcon() { inserted = entry.createObject(menu.contentItem); menu.insertItem(0, inserted) }
    function removeIcon() { menu.removeItem(inserted); inserted.destroy(); inserted = null }
    Component.onCompleted: menu.open()
  )");
  ASSERT_TRUE(root);
  auto* label = root->findChild<QQuickItem*>("hnMenuItemLabel");
  ASSERT_TRUE(label);
  auto leading = [&] { return label->mapToItem(item("plain"), QPointF()).x(); };
  QCoreApplication::processEvents();
  const auto without_icon = leading();
  root->setProperty("iconName", "uqc207-configure");
  EXPECT_TRUE(QTest::qWaitFor([&] { return leading() > without_icon; }));
  const auto with_icon = leading();
  root->setProperty("showIcon", false);
  EXPECT_TRUE(QTest::qWaitFor([&] { return leading() == without_icon; }));
  root->setProperty("showIcon", true);
  EXPECT_TRUE(QTest::qWaitFor([&] { return leading() == with_icon; }));
  root->setProperty("iconName", "");
  EXPECT_TRUE(QTest::qWaitFor([&] { return leading() == without_icon; }));
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "insertIcon"));
  EXPECT_TRUE(QTest::qWaitFor([&] { return leading() == with_icon; }));
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "removeIcon"));
  EXPECT_TRUE(QTest::qWaitFor([&] { return leading() == without_icon; }));
  root->setProperty("mirror", true);
  EXPECT_TRUE(
      QTest::qWaitFor([&] { return qAbs(item("plain")->width() - leading() - label->width() - without_icon) < 0.1; }));
  root->setProperty("iconName", "uqc207-configure");
  EXPECT_TRUE(
      QTest::qWaitFor([&] { return qAbs(item("plain")->width() - leading() - label->width() - with_icon) < 0.1; }));
}

TEST_F(SharedRendering, MenuKeepsCheckActivationAndMirroredSubmenuArrow) {
  create(R"(
    property bool mirror: false
    C.Menu {
      id: menu; width: 260
      delegate: C.MenuItem { LayoutMirroring.enabled: mirror }
      C.MenuItem { objectName: "check"; text: "Check"; checkable: true; LayoutMirroring.enabled: mirror }
      C.Menu { title: "Submenu"; C.MenuItem { text: "Child" } }
    }
    property var submenuEntry: menu.itemAt(1)
    Component.onCompleted: menu.open()
  )");
  ASSERT_TRUE(root);
  auto* check = item("check");
  ASSERT_TRUE(check);
  check->forceActiveFocus(Qt::TabFocusReason);
  QTest::keyClick(window, Qt::Key_Space);
  EXPECT_TRUE(check->property("checked").toBool());
  auto* entry = root->property("submenuEntry").value<QQuickItem*>();
  ASSERT_TRUE(entry);
  auto* arrow = entry->property("arrow").value<QQuickItem*>();
  ASSERT_TRUE(arrow);
  EXPECT_GT(arrow->x(), entry->width() / 2);
  root->setProperty("mirror", true);
  EXPECT_TRUE(QTest::qWaitFor([&] { return arrow->x() < entry->width() / 2; }));
}

TEST_F(SharedRendering, KeyboardButtonActivationRetainsOwnerReasonAndFeedback) {
  create(R"(
    property int activations: 0
    Column {
      C.Button { objectName: "before"; text: "Before" }
      C.Button { objectName: "button"; text: "Test connection"; onClicked: ++activations }
      C.Button { objectName: "after"; text: "After" }
    }
  )");
  ASSERT_TRUE(root);
  item("before")->forceActiveFocus(Qt::TabFocusReason);
  QTest::keyClick(window, Qt::Key_Tab);
  ASSERT_EQ(window->activeFocusItem(), item("button"));
  EXPECT_EQ(item("button")->property("focusReason").toInt(), Qt::TabFocusReason);
  ASSERT_TRUE(item("button")->property("visualFocus").toBool());
  QTest::keyClick(window, Qt::Key_Space);
  EXPECT_EQ(root->property("activations").toInt(), 1);
  EXPECT_EQ(window->activeFocusItem(), item("button"));
  EXPECT_EQ(item("button")->property("focusReason").toInt(), Qt::TabFocusReason);
  EXPECT_TRUE(item("button")->property("visualFocus").toBool());
  QTest::keyClick(window, Qt::Key_Tab);
  EXPECT_EQ(window->activeFocusItem(), item("after"));
  QTest::keyClick(window, Qt::Key_Backtab);
  EXPECT_EQ(window->activeFocusItem(), item("button"));
  EXPECT_EQ(item("button")->property("focusReason").toInt(), Qt::BacktabFocusReason);
  EXPECT_TRUE(item("button")->property("visualFocus").toBool());
}

// Keep the complete state/provenance matrix together for this scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_F(SharedRendering, SwitchFocusOutlineSurroundsTrackInBothStates) {
  if (qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") != "Holonight") {
    GTEST_SKIP() << "Track-only outline is the requested HoloNight convention.";
  }
  create(R"(
    property bool mirror: false
    C.Switch { objectName: "switch"; x: 30; y: 30; width: 180; height: 48; text: "Enabled";
               LayoutMirroring.enabled: mirror }
    C.Button { objectName: "other"; y: 120; text: "Other" }
  )");
  ASSERT_TRUE(root);
  auto* control = item("switch");
  for (int role : {0, 1, 2, 3}) {
    control->setProperty("sizeRole", role);
    for (bool mirrored : {false, true}) {
      root->setProperty("mirror", mirrored);
      for (bool checked : {false, true}) {
        SCOPED_TRACE(role);
        SCOPED_TRACE(mirrored);
        SCOPED_TRACE(checked);
        control->setProperty("checked", checked);
        item("other")->forceActiveFocus(Qt::TabFocusReason);
        // Settle the track/thumb animation before comparing focus alone.
        QTest::qWait(180);
        const auto before = window->grabWindow();
        control->forceActiveFocus(Qt::BacktabFocusReason);
        ASSERT_EQ(window->activeFocusItem(), control);
        ASSERT_TRUE(control->property("visualFocus").toBool());
        const auto after = window->grabWindow();
        QRect changed;
        const auto dpr = window->devicePixelRatio();
        const QRect region(qRound(30 * dpr), qRound(30 * dpr), qRound(180 * dpr), qRound(48 * dpr));
        for (int pixel_y = region.top(); pixel_y <= region.bottom(); ++pixel_y) {
          for (int pixel_x = region.left(); pixel_x <= region.right(); ++pixel_x) {
            if (before.pixel(pixel_x, pixel_y) != after.pixel(pixel_x, pixel_y)) {
              changed |= QRect(pixel_x, pixel_y, 1, 1);
            }
          }
        }
        auto* indicator = control->property("indicator").value<QQuickItem*>();
        ASSERT_TRUE(indicator);
        const auto origin = indicator->mapToScene(QPointF());
        const QRect track(qRound(origin.x() * dpr), qRound(origin.y() * dpr), qRound(indicator->width() * dpr),
                          qRound(indicator->height() * dpr));
        EXPECT_GT(changed.width(), track.width());
        EXPECT_GT(changed.height(), track.height());
        EXPECT_LT(changed.width(), track.width() + (12 * dpr));
        EXPECT_LT(changed.height(), track.height() + (12 * dpr));
        EXPECT_NEAR(changed.center().x(), track.center().x(), 1);
        EXPECT_NEAR(changed.center().y(), track.center().y(), 1);
        for (int pixel_y = track.top() + 3; pixel_y < track.bottom() - 3; ++pixel_y) {
          for (int pixel_x = track.left() + 3; pixel_x < track.right() - 3; ++pixel_x) {
            EXPECT_EQ(before.pixel(pixel_x, pixel_y), after.pixel(pixel_x, pixel_y));
          }
        }
        QTest::keyClick(window, Qt::Key_Space);
        EXPECT_EQ(control->property("checked").toBool(), !checked);
        EXPECT_EQ(window->activeFocusItem(), control);
        EXPECT_TRUE(control->property("visualFocus").toBool());
      }
    }
  }
}

TEST_F(SharedRendering, ClosedComboBoxChevronRenders) {
  QQmlComponent available(&engine);
  available.setData("import org.kde.kirigamiaddons.formcard as F\nF.FormComboBoxDelegate {}", QUrl());
  if (available.isError()) {
    GTEST_SKIP() << available.errorString().toStdString();
  }
  QQmlComponent component(&engine);
  component.setData(R"(
    import QtQuick
    import QtQuick.Controls as C
    import org.kde.kirigamiaddons.formcard as F
    Window {
      visible: true; width: 640; height: 480
      Window {
        objectName: "settings"; visible: true; width: 640; height: 480
        F.FormComboBoxDelegate {
          id: form; width: 538; y: 40; text: "Color scheme"
          model: ["First", "Second", "Third"]
        }
      }
      function findCombo(item) {
        if (item instanceof C.ComboBox) return item
        for (const child of item.children) {
          const found = findCombo(child); if (found) return found
        }
        return null
      }
      property var combo: findCombo(form)
    }
  )",
                    QUrl());
  ASSERT_FALSE(component.isError()) << component.errorString().toStdString();
  root.reset(component.create());
  ASSERT_TRUE(root) << component.errorString().toStdString();
  window = root->findChild<QQuickWindow*>("settings");
  ASSERT_TRUE(window);
  ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  ASSERT_TRUE(waitForFrame(window));
  auto* combo = root->property("combo").value<QQuickItem*>();
  ASSERT_TRUE(combo);
  auto* indicator = combo->property("indicator").value<QQuickItem*>();
  ASSERT_TRUE(indicator);
  const auto image = window->grabWindow();
  const auto origin = indicator->mapToScene(QPointF());
  const auto dpr = window->devicePixelRatio();
  const QColor surface = image.pixelColor(qRound((origin.x() - 2) * dpr), qRound(origin.y() * dpr));
  int ink = 0;
  for (int pixel_y = 0; pixel_y < qRound(indicator->height() * dpr); ++pixel_y) {
    for (int pixel_x = 0; pixel_x < qRound(indicator->width() * dpr); ++pixel_x) {
      const auto color = image.pixelColor(qRound(origin.x() * dpr) + pixel_x, qRound(origin.y() * dpr) + pixel_y);
      if (std::abs(color.lightness() - surface.lightness()) > 60) {
        ++ink;
      }
    }
  }
  EXPECT_GT(ink, 5) << "Closed ComboBox indicator must contain visible chevron pixels";
}

TEST_F(SharedRendering, InstalledFormComboPopupBackground) {
  QQmlComponent available(&engine);
  available.setData("import org.kde.kirigamiaddons.formcard as F\nF.FormComboBoxDelegate {}", QUrl());
  if (available.isError()) {
    GTEST_SKIP() << available.errorString().toStdString();
  }
  QQmlComponent component(&engine);
  component.setData(R"(
    import QtQuick
    import QtQuick.Controls as C
    import org.kde.kirigamiaddons.formcard as F
    Window {
      width: 640; height: 480; visible: true; color: "#ff00ff"
      F.FormComboBoxDelegate {
        id: form; width: 400; y: 40; text: "Scheme"
        model: ["First", "Second", "Third"]
      }
      function findCombo(item) {
        if (item.popup && item.indicator) return item
        for (const child of item.children) {
          const found = findCombo(child); if (found) return found
        }
        return null
      }
      property var combo: findCombo(form)
    }
  )",
                    QUrl());
  root.reset(component.create());
  ASSERT_TRUE(root) << component.errorString().toStdString();
  window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  auto* combo = root->property("combo").value<QObject*>();
  ASSERT_TRUE(combo);
  auto* popup = combo->property("popup").value<QObject*>();
  ASSERT_TRUE(popup);
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return popup->property("opened").toBool(); }));
  ASSERT_TRUE(QTest::qWaitFor([&] { return popup->property("height").toDouble() > 50; }));
  QTest::qWait(300);  // Include the installed delegate/palette transition in the measurement.
  auto* background = popup->property("background").value<QQuickItem*>();
  ASSERT_TRUE(background);
  const auto color = background->property("color").value<QColor>();
  std::cout << "POPUP background=" << background->metaObject()->className()
            << " origin=" << background->mapToScene(QPointF()).x() << "," << background->mapToScene(QPointF()).y()
            << " dimensions=" << background->width() << "x" << background->height()
            << " visible=" << background->isVisible() << " opacity=" << background->opacity()
            << " color=" << color.name(QColor::HexArgb).toStdString() << " dpr=" << window->devicePixelRatio() << '\n';
  EXPECT_DOUBLE_EQ(background->width(), popup->property("width").toDouble());
  EXPECT_DOUBLE_EQ(background->height(), popup->property("height").toDouble());
  EXPECT_TRUE(background->isVisible());
  EXPECT_EQ(background->opacity(), 1);
  EXPECT_EQ(color.alpha(), 255);
  const auto point = background->mapToScene(QPointF(background->width() / 2, 2));
  const auto pixels = window->grabWindow();
  EXPECT_EQ(
      pixels.pixelColor(qRound(point.x() * window->devicePixelRatio()), qRound(point.y() * window->devicePixelRatio())),
      color);
  if (qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == "Holonight") {
    for (const char* inset : {"leftInset", "rightInset", "topInset", "bottomInset"}) {
      ASSERT_TRUE(popup->setProperty(inset, 3));
    }
    EXPECT_DOUBLE_EQ(background->x(), 3);
    EXPECT_DOUBLE_EQ(background->y(), 3);
    EXPECT_DOUBLE_EQ(background->width(), popup->property("width").toDouble() - 6);
    EXPECT_DOUBLE_EQ(background->height(), popup->property("height").toDouble() - 6);
    for (const char* inset : {"leftInset", "rightInset", "topInset", "bottomInset"}) {
      ASSERT_TRUE(popup->setProperty(inset, 0));
    }
    const QColor override_color("#804488cc");
    ASSERT_TRUE(QQmlProperty(combo, "palette.base").write(override_color));
    EXPECT_TRUE(QTest::qWaitFor([&] { return background->property("color").value<QColor>() == override_color; }));
    const QColor popup_override("#ff115533");
    ASSERT_TRUE(QQmlProperty(popup, "palette.base").write(popup_override));
    ASSERT_TRUE(QQmlProperty(combo, "palette.base").write(QColor("#ffaa3311")));
    EXPECT_TRUE(QTest::qWaitFor([&] { return background->property("color").value<QColor>() == popup_override; }));
  }
  QMetaObject::invokeMethod(popup, "close");
  ASSERT_TRUE(QTest::qWaitFor([&] { return !popup->property("visible").toBool(); }));
  ASSERT_TRUE(QMetaObject::invokeMethod(popup, "open"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return popup->property("opened").toBool(); }));
  EXPECT_DOUBLE_EQ(background->width(), popup->property("width").toDouble());
  EXPECT_DOUBLE_EQ(background->height(), popup->property("height").toDouble());
  QMetaObject::invokeMethod(popup, "close");
  root.reset();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

TEST_F(SharedRendering, ComboPopupBackgroundTracksLateLayout) {
  create(R"(
    Component { id: factory; C.ComboBox { objectName: "lateCombo"; model: 0 } }
    property var combo: factory.createObject(null)
    function attachCombo() { combo.parent = contentItem; combo.width = 360; combo.model = 20 }
    function openCombo() { combo.popup.open() }
    function closeCombo() { combo.popup.close() }
  )");
  ASSERT_TRUE(root);
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "attachCombo"));
  auto* combo = item("lateCombo");
  ASSERT_TRUE(combo);
  for (int cycle = 0; cycle < 2; ++cycle) {
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "openCombo"));
    auto* popup = combo->property("popup").value<QObject*>();
    ASSERT_TRUE(popup);
    ASSERT_TRUE(QTest::qWaitFor([&] { return popup->property("opened").toBool(); }));
    ASSERT_TRUE(waitForFrame(combo->window()));
    auto* background = popup->property("background").value<QQuickItem*>();
    ASSERT_TRUE(background);
    EXPECT_DOUBLE_EQ(background->width(), popup->property("width").toDouble());
    EXPECT_DOUBLE_EQ(background->height(), popup->property("height").toDouble());
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "closeCombo"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !popup->property("visible").toBool(); }));
  }
  delete combo;
}

TEST_F(SharedRendering, ScrollBarSurvivesPopupTeardown) {
  create(R"(
    Component {
      id: popupFactory
      C.Popup {
        width: 200; height: 120
        contentItem: ListView {
          model: 50; delegate: C.Label { required property int index; text: index }
          C.ScrollBar.vertical: C.ScrollBar { policy: C.ScrollBar.AlwaysOn }
          C.ScrollBar.horizontal: C.ScrollBar { policy: C.ScrollBar.AlwaysOn }
        }
      }
    }
    property var instance: null
    function openPopup() { instance = popupFactory.createObject(contentItem); instance.open() }
    function destroyPopup() { instance.close(); instance.destroy(); instance = null; gc() }
  )");
  ASSERT_TRUE(root);
  for (int i = 0; i < 10; ++i) {
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "openPopup"));
    QTest::qWait(20);  // Tear down while the ScrollBar geometry/opacity animations are live.
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "destroyPopup"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
  }
}

TEST_F(SharedRendering, ScrollViewSurvivesPageTeardown) {
  create(R"(
    Component {
      id: pageFactory
      C.ScrollView {
        width: 300; height: 200
        ListView { model: 50; delegate: C.Label { required property int index; text: index; height: 30 } }
      }
    }
    property var page: null
    function createPage() { page = pageFactory.createObject(contentItem) }
    function destroyPage() { page.destroy(); page = null; gc() }
  )");
  ASSERT_TRUE(root);
  for (int i = 0; i < 3; ++i) {
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "createPage"));
    QTest::qWait(30);  // Exercise delayed animation callbacks across page teardown.
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "destroyPage"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QTest::qWait(150);  // Exercise delayed animation callbacks across page teardown.
  }
}

TEST_F(SharedRendering, InstalledFormCardPageSurvivesTeardown) {
  QQmlComponent available(&engine);
  available.setData("import org.kde.kirigamiaddons.formcard as F\nF.FormCardPage {}", QUrl());
  if (available.isError()) {
    GTEST_SKIP() << available.errorString().toStdString();
  }
  QQmlComponent component(&engine);
  component.setData(R"(
    import QtQuick
    import QtQuick.Controls as C
    import org.kde.kirigamiaddons.formcard as F
    Window {
      width: 640; height: 480; visible: true
      Component {
        id: pageFactory
        F.FormCardPage {
          width: 600; height: 400
          F.FormCard {
            F.FormComboBoxDelegate { text: "Scheme"; model: ["Dark", "Light"] }
            Repeater { model: 20; F.FormTextDelegate { text: "Setting" } }
          }
        }
      }
      property var page: null
      function createPage() { page = pageFactory.createObject(contentItem) }
      function destroyPage() { page.destroy(); page = null; gc() }
    }
  )",
                    QUrl());
  root.reset(component.create());
  ASSERT_TRUE(root) << component.errorString().toStdString();
  window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window);
  ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  for (int i = 0; i < 3; ++i) {
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "createPage"));
    QTest::qWait(150);  // Exercise delayed animation callbacks across page teardown.
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "destroyPage"));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
  }
}

TEST_F(SharedRendering, ScrollBarSurvivesWindowTeardown) {
  create(R"(
    C.ScrollBar { orientation: Qt.Vertical; height: 240; size: 0.7; active: true }
    C.ScrollBar { orientation: Qt.Horizontal; width: 240; size: 0.7; active: true }
  )");
  ASSERT_TRUE(root);
  QTest::qWait(300);  // Let scroll bar animations run before destroying the window.
  root.reset();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

TEST_F(SharedRendering, AsyncSettingsDelegatesKeepGuiThreadAffinity) {
  // Haruna creates its settings window asynchronously and reuses shortcut delegates.
  // Exercise completion, cancellation and recreation without moving QML objects to workers.
  create(R"(
    Loader {
      id: settingsLoader; objectName: "settingsLoader"
      active: false; asynchronous: true
      sourceComponent: C.ApplicationWindow {
        width: 360; height: 240; visible: true
        C.ScrollView {
          anchors.fill: parent
          ListView {
            id: list; objectName: "settingsList"
            model: 100; reuseItems: true
            delegate: C.ItemDelegate {
              required property int index
              width: list.width; text: "Setting " + index
              highlighted: index === list.currentIndex
            }
          }
        }
      }
    }
  )");
  ASSERT_TRUE(root);
  engine.setIncubationController(window->incubationController());
  auto* loader = root->findChild<QObject*>("settingsLoader");
  ASSERT_TRUE(loader);
  for (int cycle = 0; cycle < 6; ++cycle) {
    ASSERT_TRUE(loader->setProperty("active", true));
    if (cycle % 2 == 0) {
      ASSERT_TRUE(QTest::qWaitFor([&] { return loader->property("status").toInt() == 1; }));
      auto* settings = loader->property("item").value<QObject*>();
      ASSERT_TRUE(settings);
      auto* settings_window = qobject_cast<QQuickWindow*>(settings);
      ASSERT_TRUE(settings_window);
      std::atomic<bool> synchronized = false;
      std::atomic<bool> threaded = false;
      auto* gui_thread = engine.thread();
      const auto connection = QObject::connect(
          settings_window, &QQuickWindow::beforeSynchronizing, settings_window,
          [&] {
            threaded = QThread::currentThread() != gui_thread;
            synchronized = true;
          },
          Qt::DirectConnection);
      const auto disconnect = qScopeGuard([&] { QObject::disconnect(connection); });
      auto* list = settings->findChild<QQuickItem*>("settingsList");
      ASSERT_TRUE(list);
      for (int index : {0, 80, 10}) {
        ASSERT_TRUE(list->setProperty("currentIndex", index));
        ASSERT_TRUE(QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, index), Q_ARG(int, 0)));
        ASSERT_TRUE(waitForFrame(list->window()));
        for (auto* child : settings->findChildren<QObject*>()) {
          EXPECT_EQ(child->thread(), engine.thread()) << child->metaObject()->className();
        }
      }
      EXPECT_TRUE(synchronized.load());
      if (qEnvironmentVariable("QSG_RENDER_LOOP") == "threaded" && qEnvironmentVariable("QT_QUICK_BACKEND") == "rhi") {
        EXPECT_TRUE(threaded.load());
      }
      std::cout << "SETTINGS dpr=" << settings_window->devicePixelRatio() << " threadedSync=" << threaded.load()
                << '\n';
    }
    ASSERT_TRUE(loader->setProperty("active", false));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    engine.collectGarbage();
    EXPECT_EQ(loader->property("status").toInt(), 0);
  }
  engine.setIncubationController(nullptr);
}

TEST_F(SharedRendering, ScrollBarApplicationEngineTeardown) {
  for (int i = 0; i < 3; ++i) {
    QQmlApplicationEngine application;
    application.addImportPath(qEnvironmentVariable("UQC_IMPORT_PATH", QStringLiteral(HOLONIGHT_QML_IMPORT_PATH)));
    application.loadData(R"(
      import QtQuick
      import QtQuick.Controls as C
      Window {
        visible: true; width: 400; height: 300
        C.ComboBox { id: combo; model: 50 }
        Component.onCompleted: combo.popup.open()
      }
    )");
    ASSERT_FALSE(application.rootObjects().isEmpty());
    QCoreApplication::processEvents();
  }
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}
}  // namespace

// Keep the host-surface rendering matrix together for this scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_F(SharedRendering, KeyHintShowsHostSurfaceAndMatchingGlyphColor) {
  QQmlComponent component(&engine);
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    Window {
      width: 360; height: 240; visible: true
      Column {
        Repeater {
          model: [HoloniightPalette.background, HoloniightPalette.surfaceSelected,
                  HoloniightPalette.surfaceRaised]
          delegate: Rectangle {
            id: surface
            required property color modelData
            required property int index
            width: 360; height: 80
            color: modelData
            HnKeyHint {
              objectName: "surfaceHint" + surface.index
              x: 16; y: 12; width: 320; height: 56
              keyGroups: [[Qt.Key_Return], [Qt.Key_Escape]]
              borderColor: HoloniightPalette.accentCyan
              foregroundColor: borderColor
            }
          }
        }
      }
    }
  )",
                    QUrl{});
  root.reset(component.create());
  ASSERT_TRUE(root) << component.errorString().toStdString();
  window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_NE(window, nullptr);
  ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  const QImage rendered = window->grabWindow();
  ASSERT_FALSE(rendered.isNull());
  const qreal dpr = window->devicePixelRatio();
  for (int index = 0; index < 3; ++index) {
    const QByteArray name = QStringLiteral("surfaceHint%1").arg(index).toUtf8();
    auto* hint = item(name.constData());
    ASSERT_NE(hint, nullptr);
    const QPointF origin = hint->mapToScene(QPointF());
    const QColor surface = rendered.pixelColor(qRound(2 * dpr), qRound((origin.y() + 12) * dpr));
    EXPECT_EQ(rendered.pixelColor(qRound((origin.x() + 12) * dpr), qRound((origin.y() + 12) * dpr)), surface);
    const auto foreground = hint->property("foregroundColor").value<QColor>();
    // Inspect content away from the border: both the Return vector and Esc text must use the host accent.
    const QRect content(qRound((origin.x() + 100) * dpr), qRound((origin.y() + 8) * dpr), qRound(120 * dpr),
                        qRound(40 * dpr));
    const QImage glyphs = rendered.copy(content);
    int accent_pixels = 0;
    for (int row = 0; row < glyphs.height(); ++row) {
      for (int column = 0; column < glyphs.width(); ++column) {
        accent_pixels += glyphs.pixelColor(column, row) == foreground ? 1 : 0;
      }
    }
    EXPECT_GT(accent_pixels, 0);
  }
}

// Keep the complete state/provenance matrix together for this scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_F(SharedRendering, KeyHintSymbolsRenderDistinctlyAcrossFontsAndSizes) {
  QQmlComponent component(&engine);
  component.setData(R"(
    import QtQuick
    import Holonight.Controls
    Window {
      width: 1000; height: 360; visible: true
      Column {
        Repeater {
          model: [8, 12, 18]
          delegate: Column {
            id: sizeRow
            required property int modelData
            Repeater {
              model: ["DejaVu Sans Mono", "DejaVu Sans"]
              delegate: Row {
                id: fontRow
                required property string modelData
                Repeater {
                  model: [Qt.Key_Shift, Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_Return, Qt.Key_Enter,
                          Qt.Key_Backspace, Qt.Key_Delete, Qt.Key_Space,
                          Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right]
                  delegate: HnKeyHint {
                    required property int index
                    required property int modelData
                    objectName: fontRow.modelData + sizeRow.modelData + "/" + index
                    width: 75; height: 55
                    font.family: fontRow.modelData
                    font.pointSize: sizeRow.modelData
                    keyGroups: [[modelData]]
                  }
                }
              }
            }
          }
        }
      }
    }
  )",
                    QUrl{});
  root.reset(component.create());
  ASSERT_TRUE(root) << component.errorString().toStdString();
  window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_NE(window, nullptr);
  ASSERT_TRUE(QTest::qWaitForWindowExposed(window));
  const QImage rendered = window->grabWindow();
  ASSERT_FALSE(rendered.isNull());
  const qreal dpr = window->devicePixelRatio();
  for (const auto* family : {"DejaVu Sans Mono", "DejaVu Sans"}) {
    for (const int size : {8, 12, 18}) {
      QList<QImage> symbols;
      for (int index = 0; index < 12; ++index) {
        const QByteArray name = QStringLiteral("%1%2/%3").arg(family).arg(size).arg(index).toUtf8();
        auto* hint = item(name.constData());
        ASSERT_NE(hint, nullptr);
        const QPointF origin = hint->mapToScene(QPointF());
        // Compare the content only, excluding position-dependent fractional border rasterization.
        const qreal left = hint->property("leftPadding").toReal();
        const qreal top = hint->property("topPadding").toReal();
        const QRect area(qRound((origin.x() + left) * dpr), qRound((origin.y() + top) * dpr),
                         qRound((hint->width() - (2 * left)) * dpr), qRound((hint->height() - (2 * top)) * dpr));
        const QImage symbol = rendered.copy(area);
        bool has_ink = false;
        const QColor background = symbol.pixelColor(symbol.width() - 1, symbol.height() - 1);
        for (int row = 0; row < symbol.height(); ++row) {
          for (int column = 0; column < symbol.width(); ++column) {
            if (symbol.pixelColor(column, row) != background) {
              has_ink = true;
            }
          }
        }
        EXPECT_TRUE(has_ink) << name.constData();
        for (int previous = 0; previous < symbols.size(); ++previous) {
          // Return and Enter intentionally share a symbol.
          if (index == 4 && previous == 3) {
            continue;
          }
          EXPECT_NE(symbol, symbols.at(previous)) << name.constData() << " versus " << previous;
        }
        symbols.append(symbol);
      }
    }
  }
}
