// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QColor>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlComponent>
#include <QQmlEngine>

#include <gtest/gtest.h>
#include <memory>

TEST(ControlPalette, BlendsRgbaAndLeavesUnrelatedRolesIndependent) {
  QQmlEngine engine;
  engine.addImportPath(QStringLiteral(HOLONIGHT_QML_IMPORT_PATH));
  QQmlComponent component(&engine);
  component.setData(R"(
import QtQuick
import Holonight.impl
ControlPalette {
    textRole: ControlPalette.ButtonText
    fillRole: ControlPalette.Button
    palette: Palette {
        base: "#800000ff"
        button: "#00000000"
        buttonText: "#ffffffff"
        highlight: "#ffff0000"
        highlightedText: "#ffffffff"
        mid: "#ff00ff00"
        link: "#40556677"
        shadow: "#80663399"
    }
})",
                    QUrl());
  std::unique_ptr<QObject> object(component.create());
  ASSERT_TRUE(object) << component.errorString().toStdString();
  const auto colors = object->property("colors").toMap();
  auto near = [](QColor actual, QColor expected) {
    EXPECT_NEAR(actual.redF(), expected.redF(), 0.00002);
    EXPECT_NEAR(actual.greenF(), expected.greenF(), 0.00002);
    EXPECT_NEAR(actual.blueF(), expected.blueF(), 0.00002);
    EXPECT_NEAR(actual.alphaF(), expected.alphaF(), 0.00002);
  };
  near(colors.value("surfaceHover").value<QColor>(), QColor::fromRgbF(0.1, 0.1, 0.1, 0.1));
  near(colors.value("primaryPressed").value<QColor>(), QColor::fromRgbF(0.8, 0, 0.2, 0.8 + (0.2 * 128.0 / 255)));
  near(colors.value("surfaceSelected").value<QColor>(), QColor::fromRgbF(0.12, 0, 0.88, 0.12 + (0.88 * 128.0 / 255)));
  near(colors.value("surfaceSelectedHover").value<QColor>(), QColor::fromRgbF(0.2, 0, 0.8, 0.2 + (0.8 * 128.0 / 255)));
  near(colors.value("borderSubtle").value<QColor>(), QColor::fromRgbF(0, 0.5, 0.5, 0.5 + (0.5 * 128.0 / 255)));
  EXPECT_EQ(colors.value("surfaceRaised").value<QColor>(), QColor(Qt::transparent));
  EXPECT_EQ(colors.value("surface").value<QColor>(), QColor("#800000ff"));
  EXPECT_EQ(colors.value("borderFocus").value<QColor>(), QColor("#56D7FF"));
  EXPECT_EQ(colors.value("link").value<QColor>(), QColor("#40556677"));
  near(colors.value("modalOverlay").value<QColor>(), QColor::fromRgbF(0.4, 0.2, 0.6, 128.0 / 255 * 0.5));
  near(colors.value("modelessOverlay").value<QColor>(), QColor::fromRgbF(0.4, 0.2, 0.6, 128.0 / 255 * 0.12));
}

namespace {
std::unique_ptr<QObject> createPalette(QQmlEngine& engine) {
  engine.addImportPath(QStringLiteral(HOLONIGHT_QML_IMPORT_PATH));
  QQmlComponent component(&engine);
  component.setData(R"(
import QtQuick
import Holonight.impl
ControlPalette {
    property Palette first: Palette {
        windowText: "#123456"
        text: "#654321"
        base: "#00000000"
        button: "#40887766"
        inactive.windowText: "#80775533"
        disabled.windowText: "#00000000"
    }
    property Palette second: Palette { windowText: "#112233" }
    property Palette parentColors: Palette { highlight: "#80554433" }
    property color observed
    property int notifications: 0
    palette: first
    onChanged: {
        observed = colors.textPrimary
        notifications++
    }
})",
                    QUrl());
  auto result = std::unique_ptr<QObject>(component.create());
  EXPECT_TRUE(result) << component.errorString().toStdString();
  return result;
}
}  // namespace

TEST(ControlPalette, SharesUnchangedColorsAndDetachesCallerWritesAcrossEngines) {
  QQmlEngine engine;
  QQmlEngine other_engine;
  auto object = createPalette(engine);
  auto other = createPalette(other_engine);
  ASSERT_TRUE(object && other);
  auto colors = object->property("colors").toMap();
  const auto original = object->property("colors").toMap();
  EXPECT_EQ(colors, original);
  EXPECT_TRUE(colors.isSharedWith(original));
  EXPECT_FALSE(colors.isSharedWith(other->property("colors").toMap()));
  colors.insert("textPrimary", QColor(Qt::red));
  EXPECT_EQ(object->property("colors").toMap(), original);
  const auto count = object->property("notifications");
  object->setProperty("colorGroup", QPalette::Active);
  EXPECT_EQ(object->property("notifications"), count);
  EXPECT_TRUE(original.isSharedWith(object->property("colors").toMap()));
  object->setProperty("colorGroup", QPalette::Inactive);
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#80775533"));
  object->setProperty("colorGroup", QPalette::Disabled);
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor(Qt::transparent));
  object->setProperty("colorGroup", QPalette::Active);
  object->setProperty("textRole", QPalette::Text);
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#654321"));
  const auto hover = object->property("colors").toMap().value("surfaceHover");
  object->setProperty("fillRole", QPalette::Button);
  EXPECT_NE(object->property("colors").toMap().value("surfaceHover"), hover);
  EXPECT_EQ(other->property("colors").toMap(), original);
}

TEST(ControlPalette, SourceAndInheritedChangesPreserveLocalOverrides) {
  QQmlEngine engine;
  auto object = createPalette(engine);
  ASSERT_TRUE(object);
  auto* source = object->property("first").value<QObject*>();
  auto* parent = object->property("parentColors").value<QObject*>();
  ASSERT_TRUE(source && parent);
  object->setProperty("inheritFrom", object->property("parentColors"));
  auto primary = [&] { return object->property("colors").toMap().value("primary").value<QColor>(); };
  EXPECT_EQ(primary(), QColor("#80554433"));
  parent->setProperty("highlight", QColor("#40665544"));
  EXPECT_EQ(primary(), QColor("#40665544"));
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#123456"));
  source->setProperty("windowText", QColor("#40112233"));
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#40112233"));
  object->setProperty("palette", object->property("second"));
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#112233"));
  EXPECT_EQ(primary(), QColor("#40665544"));
}

TEST(ControlPalette, AppearanceDefaultsRevalidateApplicationOverridesOnRead) {
  QQmlEngine engine;
  auto object = createPalette(engine);
  ASSERT_TRUE(object);
  const auto saved = QGuiApplication::palette();
  auto application = saved;
  application.setColor(QPalette::Highlight, QColor("#40112233"));
  application.setColor(QPalette::WindowText, QColor(Qt::red));
  QGuiApplication::setPalette(application);
  object->setProperty("appearanceDefaults", true);
  const auto first = object->property("colors").toMap();
  EXPECT_EQ(first.value("primary").value<QColor>(), QColor("#40112233"));
  EXPECT_EQ(first.value("textPrimary").value<QColor>(), QColor("#123456"));
  EXPECT_TRUE(first.isSharedWith(object->property("colors").toMap()));
  application.setColor(QPalette::Highlight, QColor(Qt::transparent));
  QGuiApplication::setPalette(application);
  EXPECT_EQ(object->property("colors").toMap().value("primary").value<QColor>(), QColor(Qt::transparent));
  object->setProperty("appearanceDefaults", false);
  EXPECT_NE(object->property("colors").toMap().value("primary").value<QColor>(), QColor(Qt::transparent));
  QGuiApplication::setPalette(saved);
}

namespace {
std::unique_ptr<QObject> iconPalette(QQmlEngine& engine) {
  engine.addImportPath(QStringLiteral(HOLONIGHT_QML_IMPORT_PATH));
  QQmlComponent component(&engine);
  component.setData(R"(
import QtQuick
import Holonight.Core
HnIconPalette {
    property Palette first: Palette {
        windowText: "#40112233"
        disabled.windowText: "transparent"
    }
    property Palette second: Palette { windowText: "#778899" }
    property color observed
    palette: first
    onChanged: if (colors.Text !== undefined) observed = colors.Text
})",
                    QUrl());
  std::unique_ptr<QObject> object(component.beginCreate(engine.rootContext()));
  EXPECT_TRUE(object) << component.errorString().toStdString();
  if (object) {
    EXPECT_TRUE(object->property("colors").toMap().isEmpty());
    component.completeCreate();
  }
  return object;
}
}  // namespace

TEST(IconPalette, ReusesOnlyWithinOneInstanceAndDetachesWrites) {
  QQmlEngine engine;
  QQmlEngine other;
  auto first = iconPalette(engine);
  auto second = iconPalette(engine);
  auto third = iconPalette(other);
  ASSERT_TRUE(first && second && third);
  auto colors = first->property("colors").toMap();
  const auto original = first->property("colors").toMap();
  EXPECT_TRUE(colors.isSharedWith(original));
  EXPECT_FALSE(colors.isSharedWith(second->property("colors").toMap()));
  EXPECT_FALSE(colors.isSharedWith(third->property("colors").toMap()));
  EXPECT_TRUE(colors.value("ExplicitText").toBool());
  EXPECT_TRUE(colors.value("disabledExplicitText").toBool());
  EXPECT_EQ(colors.value("Text").value<QColor>(), QColor("#40112233"));
  EXPECT_EQ(colors.value("disabledText").value<QColor>(), QColor(Qt::transparent));
  colors.insert("Text", QColor(Qt::red));
  EXPECT_EQ(first->property("colors").toMap(), original);
}

TEST(IconPalette, InvalidatesBeforeNotificationAndDisconnectsReplacedSources) {
  QQmlEngine engine;
  auto object = iconPalette(engine);
  ASSERT_TRUE(object);
  auto* source = object->property("first").value<QObject*>();
  auto* replacement = object->property("second").value<QObject*>();
  ASSERT_TRUE(source && replacement);
  source->setProperty("windowText", QColor("#80112233"));
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#80112233"));
  object->setProperty("palette", object->property("second"));
  EXPECT_EQ(object->property("observed").value<QColor>(), QColor("#778899"));
  const auto current = object->property("colors").toMap();
  source->setProperty("windowText", QColor(Qt::red));
  EXPECT_TRUE(current.isSharedWith(object->property("colors").toMap()));
  delete replacement;
  EXPECT_FALSE(object->property("palette").value<QObject*>());
  const auto saved = QGuiApplication::palette();
  auto palette = saved;
  palette.setColor(QPalette::WindowText, QColor("#50445566"));
  QGuiApplication::setPalette(palette);
  EXPECT_EQ(object->property("colors").toMap().value("Text").value<QColor>(), QColor("#50445566"));
  palette.setColor(QPalette::WindowText, Qt::transparent);
  QGuiApplication::setPalette(palette);
  EXPECT_EQ(object->property("colors").toMap().value("Text").value<QColor>(), QColor(Qt::transparent));
  QGuiApplication::setPalette(saved);
}
