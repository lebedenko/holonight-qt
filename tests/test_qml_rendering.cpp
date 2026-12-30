// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "qml_smoke_support.h"

#include <QPointer>
#include <QQuickAsyncImageProvider>
#include <QThread>
#include <QThreadPool>
#include <QTimer>

using namespace SmokeSupport;

TEST_F(QmlSmoke, HnIcon_LoadsWithCompatibleApi) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    HnIcon {
      source: ""
      size: 32
      iconState: HnIcon.Active
      activeColor: "#123456"
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  EXPECT_FALSE(object->property("asynchronous").toBool());
  EXPECT_EQ(object->property("size").toInt(), 32);
  EXPECT_EQ(object->property("iconState").toInt(), 3);
  EXPECT_EQ(object->property("resolvedColor").value<QColor>(), QColor(QStringLiteral("#123456")));
}

TEST_F(QmlSmoke, HnIcon_ExposesLoadFailure) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import Holonight.Core
    HnIcon {
      source: "file:///holonight/definitely-missing.svg"
      rendering: HnIcon.Original
      property bool loadFailed: hasError
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  QElapsedTimer timer;
  timer.start();
  while (!object->property("loadFailed").toBool() && timer.elapsed() < 2000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
  }
  EXPECT_TRUE(object->property("loadFailed").toBool());
}

TEST_F(QmlSmoke, HnIcon_ExplicitSourceAndRenderingContract) {
  QQmlComponent comp{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property HnIcon themeIcon: HnIcon { name: "folder"; rendering: HnIcon.Original }
      property HnIcon assetIcon: HnIcon {
        source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"
        rendering: HnIcon.Semantic
      }
      property HnIcon originalProvider: HnIcon {
        source: "image://icon/example"
        rendering: HnIcon.Original
      }
      property HnIcon unsupportedProvider: HnIcon {
        source: "image://icon/example"
        rendering: HnIcon.Semantic
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  const auto child = [&](const char* property) { return object->property(property).value<QObject*>(); };
  ASSERT_NE(child("themeIcon"), nullptr);
  EXPECT_TRUE(child("themeIcon")->property("_renderSource").toString().startsWith(QStringLiteral("image://hnicons/")));
  EXPECT_TRUE(child("assetIcon")->property("_renderSource").toString().startsWith(QStringLiteral("image://hnicons/")));
  EXPECT_EQ(child("originalProvider")->property("_renderSource").toUrl().toString(),
            QStringLiteral("image://icon/example"));
  EXPECT_TRUE(child("unsupportedProvider")->property("hasError").toBool());
}

TEST_F(QmlSmoke, HnIcon_ProviderUrlUpdatesWhenColorChanges) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Core
    HnIcon {
      source: "qrc:/Holonight/test.svg"
      normalColor: "#ff0000"
      property string initialRenderSource: ""
      Component.onCompleted: {
        initialRenderSource = _renderSource
        normalColor = "#00ff00"
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);
  const QString initial = object->property("initialRenderSource").toString();
  const QString updated = object->property("_renderSource").toString();
  EXPECT_TRUE(initial.startsWith(QStringLiteral("image://hnicons/")));
  EXPECT_TRUE(updated.startsWith(QStringLiteral("image://hnicons/")));
  EXPECT_NE(initial, updated);
}

TEST_F(QmlSmoke, HnIcon_ProviderUrlUpdatesWhenPaletteReloads) {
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
    HnIcon {
      source: "qrc:/Holonight/test.svg"
      property string initialRenderSource: ""
      property int initialRevision: -1
      property int currentRevision: HoloniightPalette.revision
      Component.onCompleted: {
        initialRenderSource = _renderSource
        initialRevision = HoloniightPalette.revision
      }
      function reloadPalette() {
        HoloniightPalette.reload()
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> object{comp.create()};
  ASSERT_NE(object, nullptr);

  const QString initial = object->property("initialRenderSource").toString();
  writeAppearance(path, "holonight-light");
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadPalette", Qt::DirectConnection));
  QCoreApplication::processEvents(QEventLoop::AllEvents, 50);

  const QString updated = object->property("_renderSource").toString();
  EXPECT_GT(object->property("currentRevision").toInt(), object->property("initialRevision").toInt());
  EXPECT_TRUE(initial.startsWith(QStringLiteral("image://hnicons/")));
  EXPECT_TRUE(updated.startsWith(QStringLiteral("image://hnicons/")));
  EXPECT_NE(initial, updated);

  writeAppearance(path);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reloadPalette", Qt::DirectConnection));
}

TEST_F(QmlSmoke, HnSeparator_ExposesDefaultsAndNormalizesSizing) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Controls
    Item {
      property alias separator: separator
      property bool ignored: separator.Accessible.ignored
      property int solid: HnSeparator.Solid
      property int fadeEnd: HnSeparator.FadeEnd
      HnSeparator { id: separator; width: 120 }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);
  auto* separator = root->property("separator").value<QObject*>();
  ASSERT_NE(separator, nullptr);

  const Holonight::ColorTokens tok = canonicalDefaultTokens();
  EXPECT_EQ(separator->property("orientation").toInt(), Qt::Horizontal);
  EXPECT_EQ(separator->property("fadeMode").toInt(), root->property("solid").toInt());
  EXPECT_EQ(root->property("fadeEnd").toInt(), 3);
  EXPECT_EQ(separator->property("color").value<QColor>(), tok.borderPassive);
  EXPECT_DOUBLE_EQ(separator->property("thickness").toDouble(), 1.0);
  EXPECT_DOUBLE_EQ(separator->property("implicitWidth").toDouble(), 0.0);
  EXPECT_DOUBLE_EQ(separator->property("implicitHeight").toDouble(), 1.0);
  EXPECT_DOUBLE_EQ(separator->property("height").toDouble(), 1.0);
  EXPECT_TRUE(root->property("ignored").toBool());

  ASSERT_TRUE(separator->setProperty("orientation", Qt::Vertical));
  EXPECT_DOUBLE_EQ(separator->property("implicitWidth").toDouble(), 1.0);
  EXPECT_DOUBLE_EQ(separator->property("implicitHeight").toDouble(), 0.0);
  EXPECT_DOUBLE_EQ(separator->property("width").toDouble(), 120.0);
  ASSERT_TRUE(separator->setProperty("orientation", 999));
  EXPECT_EQ(separator->property("effectiveOrientation").toInt(), Qt::Horizontal);
  ASSERT_TRUE(separator->setProperty("thickness", -4.0));
  EXPECT_DOUBLE_EQ(separator->property("implicitWidth").toDouble(), 0.0);
  EXPECT_DOUBLE_EQ(separator->property("implicitHeight").toDouble(), 0.0);
}

TEST_F(QmlSmoke, HnSeparator_AnchorOnlyLayoutsOccupyTheirMinorAxis) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Controls
    Item {
      width: 180; height: 120
      property alias horizontal: horizontal
      property alias vertical: vertical
      HnSeparator {
        id: horizontal
        anchors { left: parent.left; right: parent.right; top: parent.top }
      }
      HnSeparator {
        id: vertical
        orientation: Qt.Vertical
        anchors { top: parent.top; bottom: parent.bottom; left: parent.left }
      }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);
  const auto* horizontal = qobject_cast<QQuickItem*>(root->property("horizontal").value<QObject*>());
  const auto* vertical = qobject_cast<QQuickItem*>(root->property("vertical").value<QObject*>());
  ASSERT_NE(horizontal, nullptr);
  ASSERT_NE(vertical, nullptr);

  const qreal thickness = 1.0;
  EXPECT_DOUBLE_EQ(horizontal->width(), 180.0);
  EXPECT_DOUBLE_EQ(horizontal->height(), thickness);
  EXPECT_DOUBLE_EQ(vertical->width(), thickness);
  EXPECT_DOUBLE_EQ(vertical->height(), 120.0);
  auto* horizontal_line = horizontal->findChild<QQuickItem*>("separatorLine");
  auto* vertical_line = vertical->findChild<QQuickItem*>("separatorLine");
  ASSERT_NE(horizontal_line, nullptr);
  ASSERT_NE(vertical_line, nullptr);
  EXPECT_TRUE(horizontal_line->isVisible());
  EXPECT_TRUE(vertical_line->isVisible());
}

TEST_F(QmlSmoke, HnSeparator_ResolvesFadeProfilesAndUsesInheritedOpacity) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Controls
    HnSeparator {
      width: 120
      color: Qt.rgba(0.2, 0.4, 0.6, 0.5)
      opacity: 0.4
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> separator{comp.create()};
  ASSERT_NE(separator, nullptr);
  auto* start = separator->findChild<QObject*>(QStringLiteral("separatorStartStop"));
  auto* middle = separator->findChild<QObject*>(QStringLiteral("separatorMiddleStop"));
  auto* end = separator->findChild<QObject*>(QStringLiteral("separatorEndStop"));
  ASSERT_NE(start, nullptr);
  ASSERT_NE(middle, nullptr);
  ASSERT_NE(end, nullptr);

  EXPECT_DOUBLE_EQ(separator->property("opacity").toDouble(), 0.4);
  EXPECT_EQ(separator->metaObject()->indexOfProperty("centerOpacity"), -1);
  EXPECT_EQ(separator->metaObject()->indexOfProperty("edgeOpacity"), -1);
  EXPECT_NEAR(start->property("color").value<QColor>().alphaF(), 0.5, 0.0001);
  EXPECT_NEAR(end->property("color").value<QColor>().alphaF(), 0.5, 0.0001);

  ASSERT_TRUE(separator->setProperty("fadeMode", 1));
  EXPECT_EQ(start->property("color").value<QColor>().alphaF(), 0.0);
  EXPECT_NEAR(middle->property("color").value<QColor>().alphaF(), 0.5, 0.0001);
  EXPECT_EQ(end->property("color").value<QColor>().alphaF(), 0.0);

  ASSERT_TRUE(separator->setProperty("fadeMode", 2));
  EXPECT_EQ(start->property("color").value<QColor>().alphaF(), 0.0);
  EXPECT_NEAR(middle->property("color").value<QColor>().alphaF(), 0.5, 0.0001);
  EXPECT_NEAR(end->property("color").value<QColor>().alphaF(), 0.5, 0.0001);

  ASSERT_TRUE(separator->setProperty("fadeMode", 3));
  EXPECT_NEAR(start->property("color").value<QColor>().alphaF(), 0.5, 0.0001);
  EXPECT_EQ(end->property("color").value<QColor>().alphaF(), 0.0);
  ASSERT_TRUE(separator->setProperty("fadeMode", 999));
  EXPECT_EQ(separator->property("effectiveFadeMode").toInt(), 0);
}

TEST_F(QmlSmoke, HnSeparator_TracksScenePositionAndPaintedGeometry) {
  QQmlComponent comp = QQmlComponent{&engine_};
  comp.setData(R"(
    import QtQuick
    import Holonight.Controls
    Item {
      id: ancestor
      y: 0.2
      property alias separator: separator
      HnSeparator { id: separator; y: 0.3; width: 100 }
    }
  )",
               QUrl{});
  ASSERT_EQ(comp.status(), QQmlComponent::Ready) << comp.errorString().toStdString();
  std::unique_ptr<QObject> root{comp.create()};
  ASSERT_NE(root, nullptr);
  auto* separator = qobject_cast<QQuickItem*>(root->property("separator").value<QObject*>());
  ASSERT_NE(separator, nullptr);
  auto* geometry = separator->findChild<QObject*>(QStringLiteral("separatorGeometry"));
  auto* line = separator->findChild<QQuickItem*>(QStringLiteral("separatorLine"));
  ASSERT_NE(geometry, nullptr);
  ASSERT_NE(line, nullptr);

  const qreal dpr = geometry->property("effectiveDevicePixelRatio").toReal();
  const qreal scene_y = separator->mapToScene(QPointF{}).y();
  EXPECT_NEAR(std::round((scene_y + line->y()) * dpr), (scene_y + line->y()) * dpr, 0.000001);
  EXPECT_NEAR(line->mapRectToScene(line->boundingRect()).height() * dpr, 1.0, 0.000001);

  ASSERT_TRUE(root->setProperty("y", 0.6));
  const qreal moved_scene_y = separator->mapToScene(QPointF{}).y();
  EXPECT_NEAR(std::round((moved_scene_y + line->y()) * dpr), (moved_scene_y + line->y()) * dpr, 0.000001);

  ASSERT_TRUE(separator->setProperty("orientation", Qt::Vertical));
  EXPECT_FALSE(line->isVisible());
  ASSERT_TRUE(separator->setProperty("height", 80.0));
  EXPECT_TRUE(line->isVisible());
  EXPECT_NEAR(line->mapRectToScene(line->boundingRect()).width() * dpr, 1.0, 0.000001);
  EXPECT_NEAR(line->mapRectToScene(line->boundingRect()).height(), 80.0, 1e-6);
  ASSERT_TRUE(separator->setProperty("thickness", 0.0));
  EXPECT_FALSE(line->isVisible());
}

TEST_F(QmlSmoke, HnSeparator_CenterOriginResizeUpdatesAlignment) {
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import Holonight.Controls
    Item {
      width: 80; height: 80; scale: 0.5
      Item {
        scale: 2; width: 40; height: 40
        HnSeparator { objectName: "separator"; width: 30; height: 30 }
      }
    }
  )",
                    QUrl());
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  std::unique_ptr<QObject> object(component.create());
  auto* root = qobject_cast<QQuickItem*>(object.get());
  ASSERT_NE(root, nullptr);
  auto* separator = root->findChild<QQuickItem*>("separator");
  ASSERT_NE(separator, nullptr);
  auto* line = separator->findChild<QQuickItem*>("separatorLine");
  ASSERT_NE(line, nullptr);
  for (bool vertical : {false, true}) {
    separator->setProperty("orientation", vertical ? Qt::Vertical : Qt::Horizontal);
    for (qreal size : {81.3, 83.7, 80.0}) {
      root->setWidth(size);
      root->setHeight(size);
      const QPointF origin = separator->mapToScene(QPointF{});
      const QRectF bounds = line->mapRectToScene(line->boundingRect());
      EXPECT_NEAR(vertical ? bounds.left() : bounds.top(), std::round(vertical ? origin.x() : origin.y()), 1e-6);
    }
  }
}

TEST_F(QmlSmoke, HnSeparator_ZeroScaleSuppressesTinyPaintedGeometryAndRecovers) {
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import Holonight.Controls
    Item {
      scale: 10000000; transformOrigin: Item.TopLeft
      HnSeparator { width: 40 }
    }
  )",
                    QUrl());
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  std::unique_ptr<QObject> object(component.create());
  auto* root = qobject_cast<QQuickItem*>(object.get());
  ASSERT_NE(root, nullptr);
  auto* geometry = root->findChild<QObject*>("separatorGeometry");
  auto* line = root->findChild<QQuickItem*>("separatorLine");
  ASSERT_TRUE(geometry && line);
  EXPECT_TRUE(line->isVisible());
  EXPECT_GT(geometry->property("paintedRect").toRectF().height(), 0);
  EXPECT_LT(geometry->property("paintedRect").toRectF().height(), 1e-6);
  root->setScale(0);
  EXPECT_FALSE(line->isVisible());
  EXPECT_DOUBLE_EQ(geometry->property("paintedRect").toRectF().height(), 0);
  EXPECT_DOUBLE_EQ(geometry->property("paintedRect").toRectF().y(), 0);
  root->setScale(10000000);
  EXPECT_TRUE(line->isVisible());
  EXPECT_GT(geometry->property("paintedRect").toRectF().height(), 0);
}

TEST_F(QmlSmoke, HnSeparator_FractionalScrollingKeepsLayoutStable) {
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import QtQuick.Layouts
    import Holonight.Controls
    Item {
      width: 400; height: 300
      Flickable {
        id: flick; objectName: "scroll"; anchors.fill: parent
        contentWidth: width; contentHeight: column.implicitHeight
        ColumnLayout {
          id: column; width: flick.width
          Repeater {
            model: 24
            HnSettingsRow {
              titleText: "Scrolling row"; dividerVisible: true
              Layout.fillWidth: true
            }
          }
          RowLayout {
            Layout.fillWidth: true
            HnSeparator { orientation: Qt.Vertical; Layout.preferredHeight: 40 }
            ColumnLayout {
              Layout.fillWidth: true
              HnSeparator { Layout.fillWidth: true }
              Item { Layout.preferredHeight: 40 }
            }
          }
        }
      }
    }
  )",
                    QUrl());
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  std::unique_ptr<QObject> object(component.create());
  auto* root = qobject_cast<QQuickItem*>(object.get());
  ASSERT_NE(root, nullptr);
  auto* flick = root->findChild<QQuickItem*>("scroll");
  ASSERT_NE(flick, nullptr);
  QList<QObject*> geometries;
  QList<QQuickItem*> pending{root};
  while (!pending.isEmpty()) {
    auto* item = pending.takeLast();
    if (item->objectName() == QStringLiteral("separatorGeometry")) {
      geometries.append(item);
    }
    pending.append(item->childItems());
  }
  ASSERT_EQ(geometries.size(), 26);
  for (qreal scale : {1.3, -1.3, 0.7, -0.7}) {
    root->setScale(scale);
    for (int pass = 0; pass < 5; ++pass) {
      QCoreApplication::processEvents();
    }
    std::vector<std::unique_ptr<QSignalSpy>> spies;
    QList<QSizeF> sizes;
    for (auto* geometry : geometries) {
      spies.emplace_back(std::make_unique<QSignalSpy>(geometry, SIGNAL(logicalThicknessChanged())));
      auto* slot = qobject_cast<QQuickItem*>(geometry)->parentItem();
      sizes.append(QSizeF(slot->implicitWidth(), slot->implicitHeight()));
    }
    const qreal content_height = flick->property("contentHeight").toReal();
    for (int step = 0; step < 4096; ++step) {
      // Sweep both ways through integer and binary exponent boundaries.
      const int offset = step < 2048 ? step : 4095 - step;
      flick->setProperty("contentY", (offset * 0.731) + 0.13);
      for (qsizetype index = 0; index < geometries.size(); ++index) {
        auto* geometry = geometries[index];
        auto* slot = qobject_cast<QQuickItem*>(geometry)->parentItem();
        EXPECT_EQ(QSizeF(slot->implicitWidth(), slot->implicitHeight()), sizes[index]);
        auto* line = slot->findChild<QQuickItem*>("separatorLine");
        ASSERT_NE(line, nullptr);
        const QRectF bounds = line->mapRectToScene(line->boundingRect());
        const qreal dpr = geometry->property("effectiveDevicePixelRatio").toReal();
        const bool vertical = geometry->property("orientation").toInt() == Qt::Vertical;
        const qreal edge = (vertical ? bounds.left() : bounds.top()) * dpr;
        EXPECT_NEAR(edge, std::round(edge), 1e-6);
        EXPECT_NEAR((vertical ? bounds.width() : bounds.height()) * dpr, 1, 1e-6);
      }
      if (step % 128 == 0) {
        bool heartbeat = false;
        QMetaObject::invokeMethod(flick, [&] { heartbeat = true; }, Qt::QueuedConnection);
        QCoreApplication::processEvents();
        EXPECT_TRUE(heartbeat);
        EXPECT_DOUBLE_EQ(flick->property("contentHeight").toReal(), content_height);
      }
    }
    EXPECT_DOUBLE_EQ(flick->property("contentHeight").toReal(), content_height);
    for (const auto& spy : spies) {
      EXPECT_EQ(spy->count(), 0);
    }
  }
}

TEST_F(QmlSmoke, HnSeparator_ReentrantUpdatesCoalesceAndSurviveReparenting) {
  class QueuedCounter : public QObject {
   public:
    int delivered = 0;
    bool eventFilter(QObject* watched, QEvent* event) override {
      Q_UNUSED(watched);
      if (event->type() == QEvent::MetaCall) {
        ++delivered;
      }
      return false;
    }
  } counter;
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import Holonight.Controls
    Item {
      id: root; width: 200; height: 200
      property bool mutate: false
      Item { id: other; objectName: "other"; width: 80; height: 80 }
      HnSeparator {
        id: separator; objectName: "separator"; width: 100
        onImplicitHeightChanged: {
          if (root.mutate) {
            root.mutate = false
            for (let i = 0; i < 32; ++i) { root.x = i * 0.13; root.y = i * 0.17 }
            separator.parent = other
          }
        }
      }
    }
  )",
                    QUrl());
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  std::unique_ptr<QObject> object(component.create());
  auto* separator = object->findChild<QQuickItem*>("separator");
  ASSERT_NE(separator, nullptr);
  auto* geometry = separator->findChild<QObject*>("separatorGeometry");
  ASSERT_NE(geometry, nullptr);
  QCoreApplication::processEvents();
  geometry->installEventFilter(&counter);
  object->setProperty("mutate", true);
  separator->setProperty("thickness", 2);
  QCoreApplication::sendPostedEvents(geometry, QEvent::MetaCall);
  EXPECT_EQ(counter.delivered, 1);
  EXPECT_DOUBLE_EQ(separator->implicitHeight(), 2);
  auto* line = separator->findChild<QQuickItem*>("separatorLine");
  ASSERT_NE(line, nullptr);
  const QRectF bounds = line->mapRectToScene(line->boundingRect());
  EXPECT_NEAR(bounds.height(), 2, 1e-6);
  EXPECT_NEAR(bounds.top(), std::round(separator->mapToScene(QPointF{}).y()), 1e-6);
  for (int pass = 0; pass < 5; ++pass) {
    QCoreApplication::processEvents();
  }
  EXPECT_EQ(counter.delivered, 1);
  separator->setProperty("orientation", Qt::Vertical);
  EXPECT_DOUBLE_EQ(separator->implicitWidth(), 2);
  object->findChild<QQuickItem*>("other")->setScale(2);
  EXPECT_DOUBLE_EQ(separator->implicitWidth(), 1);
  separator->setProperty("orientation", Qt::Horizontal);
  object->setProperty("mutate", true);
  separator->setProperty("thickness", 3);
  const int delivered_before_destruction = counter.delivered;
  object.reset();
  QCoreApplication::processEvents();
  EXPECT_EQ(counter.delivered, delivered_before_destruction);
}

// Keep the exhaustive geometry matrix in a single test scenario.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
TEST_F(QmlSmoke, HnSeparator_CompleteRectangleAlignmentAndInvalidGeometry) {
  using Holonight::SeparatorCrossAlignment;
  for (qreal dpr : {1.0, 1.25, 1.5, 1.75, 2.0}) {
    for (qreal scale : {0.5, -0.5, 1.0, -1.0, 1.25, -1.25, 2.0, -2.0}) {
      for (qreal origin : {-12.501, -12.5, -12.499, -0.5, 0.0, 0.499, 0.5, 0.501, 12.5}) {
        for (int stroke : {1, 2, 3}) {
          for (bool vertical : {false, true}) {
            for (auto align : {
                     SeparatorCrossAlignment::Leading,
                     SeparatorCrossAlignment::Center,
                     SeparatorCrossAlignment::Trailing,
                 }) {
              SCOPED_TRACE(::testing::Message()
                           << "dpr=" << dpr << " scale=" << scale << " origin=" << origin << " stroke=" << stroke
                           << " vertical=" << vertical << " align=" << static_cast<int>(align));
              const auto rectangle =
                  Holonight::separatorRectangle(QRectF(0, 0, 30.3, 30.3), QPointF(origin / dpr, origin / dpr),
                                                QPointF(scale, scale), dpr, stroke, vertical, align);
              ASSERT_FALSE(rectangle.isEmpty());
              const qreal minor = vertical ? rectangle.width() : rectangle.height();
              EXPECT_NEAR(minor * dpr * std::abs(scale), stroke, 1e-9);
              for (qreal boundary : {rectangle.left(), rectangle.right(), rectangle.top(), rectangle.bottom()}) {
                const qreal physical = origin + (boundary * scale * dpr);
                EXPECT_NEAR(physical, std::floor(physical + 0.5), 1e-9);
              }
              const qreal leading = origin + ((vertical ? rectangle.left() : rectangle.top()) * scale * dpr);
              const qreal trailing = leading + std::copysign(stroke, scale);
              if (align == SeparatorCrossAlignment::Leading) {
                EXPECT_NEAR(leading, std::floor(origin + 0.5), 1e-9);
              }
              if (align == SeparatorCrossAlignment::Trailing) {
                EXPECT_NEAR(trailing, std::floor(origin + (30.3 * scale * dpr) + 0.5), 1e-9);
              }
              if (align == SeparatorCrossAlignment::Center) {
                EXPECT_NEAR(leading,
                            std::floor(origin + (((30.3 * scale * dpr) - std::copysign(stroke, scale)) / 2) + 0.5),
                            1e-9);
              }
            }
          }
        }
      }
    }
  }
  const qreal infinity = std::numeric_limits<qreal>::infinity();
  const qreal nan = std::numeric_limits<qreal>::quiet_NaN();
  for (qreal invalid : {0.0, infinity, -infinity, nan}) {
    EXPECT_TRUE(Holonight::separatorRectangle(QRectF(0, 0, 30, 30), {}, QPointF(invalid, 1), 1.25, 1, false,
                                              SeparatorCrossAlignment::Leading)
                    .isEmpty());
    EXPECT_TRUE(Holonight::separatorRectangle(QRectF(0, 0, 30, 30), {}, QPointF(1, 1), invalid, 1, false,
                                              SeparatorCrossAlignment::Leading)
                    .isEmpty());
  }
  for (int stroke : {0, -1}) {
    EXPECT_TRUE(Holonight::separatorRectangle(QRectF(0, 0, 30, 30), {}, QPointF(1, 1), 1.25, stroke, false,
                                              SeparatorCrossAlignment::Leading)
                    .isEmpty());
  }
  EXPECT_TRUE(Holonight::separatorRectangle(QRectF(0, 0, 30, 30), QPointF(std::numeric_limits<qreal>::max(), 0),
                                            QPointF(1, 1), 2, 1, false, SeparatorCrossAlignment::Leading)
                  .isEmpty());
}

TEST_F(QmlSmoke, IconProviderOptionsKeepLegacyApiAndResolveSelectionOnce) {
  QQmlComponent component{&engine_};
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property string legacy: HnIconProvider.sourceUrl("folder", 24, "red", "blue", "green", "yellow", "magenta", 7, true)
      property string selected: HnIconProvider.sourceUrlWithOptions("folder", 24, {
        color: "red", highlight: "blue", positive: "green", neutral: "yellow", negative: "magenta",
        accent: "#80123456", background: "black", highlightedText: "white", state: 4, dpr: 2
      })
      property string normal: HnIconProvider.sourceUrlWithOptions("folder", 24, {
        color: "red", highlight: "blue", positive: "green", neutral: "yellow", negative: "magenta",
        accent: "#80123456", background: "black", highlightedText: "white", state: 0, dpr: 2
      })
    })",
                    QUrl{});
  ASSERT_EQ(component.status(), QQmlComponent::Ready) << component.errorString().toStdString();
  const std::unique_ptr<QObject> object{component.create()};
  ASSERT_TRUE(object);
  const QUrlQuery legacy{QUrl(object->property("legacy").toString())};
  EXPECT_FALSE(legacy.hasQueryItem("accent"));
  EXPECT_EQ(legacy.queryItemValue("revision"), "7");
  EXPECT_EQ(legacy.queryItemValue("color"), "#ffff0000");
  const QUrlQuery selected{QUrl(object->property("selected").toString())};
  EXPECT_EQ(selected.queryItemValue("color"), "#ffffffff");
  EXPECT_EQ(selected.queryItemValue("highlight"), "#ffffffff");
  EXPECT_EQ(selected.queryItemValue("background"), "#ff0000ff");
  EXPECT_EQ(QColor(selected.queryItemValue("accent")).alpha(), 128);
  EXPECT_NE(object->property("selected"), object->property("normal"));
}

TEST_F(QmlSmoke, IconProviderRevisionTracksArtworkAtRequestedScale) {
  const QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QDir theme{directory.filePath("revision-test")};
  ASSERT_TRUE(theme.mkpath("24x24"));
  ASSERT_TRUE(theme.mkpath("24x24@2"));
  const auto write = [&](const QString& name, const QByteArray& bytes) {
    QFile file{theme.filePath(name)};
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(file.write(bytes), bytes.size());
  };
  write("index.theme", R"([Icon Theme]
Name=Revision Test
Directories=24x24,24x24@2

[24x24]
Size=24
Type=Fixed

[24x24@2]
Size=24
Scale=2
Type=Fixed
)");
  const QByteArray standard = R"(<svg xmlns="http://www.w3.org/2000/svg"><rect width="24" height="24"/></svg>)";
  const QByteArray high_dpi = R"(<svg xmlns="http://www.w3.org/2000/svg"><rect width="48" height="48"/></svg>)";
  write("24x24/revision-test-icon.svg", standard);
  write("24x24@2/revision-test-icon.svg", high_dpi);

  const auto old_name = QIcon::themeName();
  const auto old_paths = QIcon::themeSearchPaths();
  const auto restore_theme = qScopeGuard([&] {
    QIcon::setThemeName(old_name);
    QIcon::setThemeSearchPaths(old_paths);
  });
  QIcon::setThemeName("revision-test");
  QIcon::setThemeSearchPaths({directory.path()});

  QQmlComponent component{&engine_};
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
      property string legacy: HnIconProvider.sourceUrl("revision-test-icon", 24, "white", "white", "white", "white", "white")
      function scaledUrl(): string {
        return HnIconProvider.sourceUrlWithOptions("revision-test-icon", 24, { color: "white", dpr: 2 })
      }
    })",
                    QUrl{});
  ASSERT_EQ(component.status(), QQmlComponent::Ready) << component.errorString().toStdString();
  const std::unique_ptr<QObject> object{component.create()};
  ASSERT_TRUE(object);
  const auto hash = [](const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
  };
  const auto revision = [](const QString& url) { return QUrlQuery{QUrl{url}}.queryItemValue("sourceRevision"); };
  EXPECT_EQ(revision(object->property("legacy").toString()), hash(standard));
  QString url;
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "scaledUrl", qReturnArg(url)));
  EXPECT_EQ(revision(url), hash(high_dpi));

  write("24x24@2/revision-test-icon.svg", standard);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "scaledUrl", qReturnArg(url)));
  EXPECT_EQ(revision(url), hash(standard));
}

TEST_F(QmlSmoke, DeferredIconDefaultIsOptInAndAllowsExplicitOverride) {
  const auto previous = qApp->property("holonightDeferredIcons");
  const auto restore = qScopeGuard([&] { qApp->setProperty("holonightDeferredIcons", previous); });
  qApp->setProperty("holonightDeferredIcons", true);
  QQmlComponent component{&engine_};
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    HnIcon { names: ["missing-first", "missing-second"] }
  )",
                    QUrl{});
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  const std::unique_ptr<QObject> icon(component.create());
  ASSERT_TRUE(icon);
  EXPECT_TRUE(icon->property("asynchronous").toBool());
  const auto url = icon->property("_renderSource").toUrl();
  EXPECT_EQ(url.host(), "hndeferredicons");
  EXPECT_FALSE(QUrlQuery(url).hasQueryItem("resolvedAsset"));
  ASSERT_TRUE(icon->setProperty("visible", false));
  EXPECT_TRUE(icon->property("_renderSource").toUrl().isEmpty());
  ASSERT_TRUE(icon->setProperty("asynchronous", false));
  EXPECT_EQ(icon->property("_renderSource").toUrl().host(), "hnicons");
}

TEST_F(QmlSmoke, DeferredIconCompletesOnReaderEvenAfterCancellation) {
  QQmlComponent component{&engine_};
  component.setData(R"(
    import Holonight.Core
    HnIcon { asynchronous: true; names: ["missing-test-icon"] }
  )",
                    QUrl{});
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  const std::unique_ptr<QObject> icon{component.create()};
  ASSERT_TRUE(icon);
  auto* provider = static_cast<QQuickAsyncImageProvider*>(engine_.imageProvider("hndeferredicons"));
  ASSERT_NE(provider, nullptr);
  const auto id = QStringLiteral("missing-test-icon?request=1");
  for (bool cancel : {false, true}) {
    std::unique_ptr<QQuickImageResponse> response{provider->requestImageResponse(id, {24, 24})};
    QSignalSpy finished(response.get(), &QQuickImageResponse::finished);
    if (cancel) {
      response->cancel();
    }
    // Model a reader still registering its response while the worker finishes.
    ASSERT_TRUE(QThreadPool::globalInstance()->waitForDone(5000));
    EXPECT_TRUE(finished.isEmpty());
    EXPECT_TRUE(QTest::qWaitFor([&] { return !finished.isEmpty(); }));
    EXPECT_EQ(finished.size(), 1);
  }

  // Simulate a retiring engine whose reader exits before processing the completion.
  QPointer<QQuickImageResponse> pending;
  const std::unique_ptr<QThread> reader{QThread::create([&] {
    pending = provider->requestImageResponse(id, {24, 24});
    pending->cancel();
  })};
  reader->start();
  ASSERT_TRUE(reader->wait(5000));
  EXPECT_TRUE(pending.isNull());
  EXPECT_TRUE(QThreadPool::globalInstance()->waitForDone(5000));
}

TEST_F(QmlSmoke, DeferredIconUsesCurrentRequestAfterVisibilityAndPaletteChanges) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto path = directory.filePath(QStringLiteral("example icon.svg"));
  QFile file{path};
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  ASSERT_GT(file.write(R"(<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24">
    <rect width="24" height="24" fill="#123456"/>
  </svg>)"),
            0);
  file.close();
  QQmlComponent component{&engine_};
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    HnIcon {
      asynchronous: true
      size: 24
    })",
                    QUrl{});
  ASSERT_EQ(component.status(), QQmlComponent::Ready) << component.errorString().toStdString();
  const std::unique_ptr<QObject> icon{component.create()};
  ASSERT_TRUE(icon);
  auto* item = qobject_cast<QQuickItem*>(icon.get());
  ASSERT_NE(item, nullptr);
  QQuickWindow window;
  item->setParentItem(window.contentItem());
  window.show();
  auto* image = icon->findChild<QObject*>(QStringLiteral("hnDeferredIconImage"));
  ASSERT_NE(image, nullptr);

  ASSERT_TRUE(icon->setProperty("source", QUrl::fromLocalFile(path)));
  const QUrlQuery query{image->property("source").toUrl()};
  EXPECT_TRUE(query.hasQueryItem(QStringLiteral("deferred")));
  EXPECT_FALSE(query.hasQueryItem(QStringLiteral("sourceRevision")));

  ASSERT_TRUE(icon->setProperty("visible", false));
  EXPECT_TRUE(image->property("source").toUrl().isEmpty());
  ASSERT_TRUE(icon->setProperty("normalColor", QColor{Qt::red}));
  ASSERT_TRUE(icon->setProperty("visible", true));
  EXPECT_TRUE(QTest::qWaitFor([&] {
    return QUrlQuery{image->property("source").toUrl()}.queryItemValue(QStringLiteral("color")) ==
           QStringLiteral("#ffff0000");
  }));
  EXPECT_TRUE(waitForPropertyInt(image, "status", 1));
  EXPECT_EQ(icon->property("implicitWidth").toInt(), 24);
  EXPECT_EQ(icon->property("implicitHeight").toInt(), 24);
}

TEST_F(QmlSmoke, HnIcon_CandidatePixelsTrackLiveThemeAndArtwork) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto old_name = QIcon::themeName();
  const auto old_paths = QIcon::themeSearchPaths();
  const auto old_fallback = QIcon::fallbackThemeName();
  const auto restore = qScopeGuard([&] {
    QIcon::setThemeSearchPaths(old_paths);
    QIcon::setThemeName(old_name);
    QIcon::setFallbackThemeName(old_fallback);
  });
  const auto write = [&](const QString& path, const QByteArray& bytes) {
    QFile file(directory.filePath(path));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(file.write(bytes), bytes.size());
  };
  for (const QString theme : {"active", "parent", "fallback"}) {
    ASSERT_TRUE(QDir(directory.path()).mkpath(theme + "/24"));
    QByteArray index = "[Icon Theme]\nDirectories=24\n";
    if (theme == "active") {
      index += "Inherits=parent\n";
    }
    write(theme + "/index.theme", index + "[24]\nSize=24\nContext=Devices\n");
  }
  const auto paint = [&](const QString& name, const QByteArray& color) {
    write(name + ".svg",
          "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><rect width='24' height='24' fill='" + color +
              "'/></svg>");
  };
  paint("active/24/drive", "red");
  paint("parent/24/card", "blue");
  paint("fallback/24/other", "green");
  write("active/24/broken.svg", "invalid");
  QIcon::setThemeSearchPaths({directory.path()});
  QIcon::setThemeName("active");
  QIcon::setFallbackThemeName("hicolor");
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    HnIcon {
      name: "drive-fast-symbolic"
      rendering: HnIcon.Original
      normalColor: "#123456"
      mutedColor: "#876543"
      property string automatic: HnIconProvider.resolve("drive-fast")
      property string exact: HnIconProvider.resolve(["drive-fast", "card"])
    })",
                    QUrl{});
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  for (bool deferred : {false, true}) {
    SCOPED_TRACE(deferred);
    QQuickWindow window;
    window.resize(24, 24);
    std::unique_ptr<QQuickItem> icon(
        qobject_cast<QQuickItem*>(component.createWithInitialProperties({{"asynchronous", deferred}})));
    ASSERT_TRUE(icon);
    icon->setParentItem(window.contentItem());
    window.show();
    ASSERT_TRUE(QTest::qWaitForWindowExposed(&window));
    const auto shows = [&](const QString& name, const QColor& color) {
      return QTest::qWaitFor(
          [&] {
            if (icon->property("resolvedName").toString() != name) {
              return false;
            }
            const auto image = window.grabWindow();
            return !image.isNull() && image.pixelColor(image.width() / 2, image.height() / 2) == color;
          },
          3000);
    };
    EXPECT_EQ(icon->property("automatic").toString(), "drive");
    EXPECT_EQ(icon->property("exact").toString(), "card");
    ASSERT_TRUE(shows("drive", Qt::red));
    const auto candidates = [&](const QStringList& names) { EXPECT_TRUE(icon->setProperty("names", names)); };
    candidates({"drive-fast"});
    EXPECT_TRUE(icon->property("hasError").toBool());
    icon->setProperty("name", "");
    ASSERT_TRUE(QTest::qWaitFor([&] { return icon->property("hasError").toBool(); }));
    EXPECT_TRUE(icon->property("resolvedName").toString().isEmpty());
    const QString unique = deferred ? "late-async" : "late-sync";
    candidates({unique, "broken", "other", "card", "drive"});
    ASSERT_TRUE(shows("card", Qt::blue));
    QIcon::setFallbackThemeName("fallback");
    ASSERT_TRUE(shows("other", QColor("green")));
    paint("active/24/" + unique, "cyan");
    ASSERT_TRUE(shows(unique, Qt::cyan));
    paint("active/24/" + unique, "magenta");
    ASSERT_TRUE(shows(unique, Qt::magenta));
    candidates({"card"});
    candidates({"drive"});
    candidates({"drive-symbolic", "card"});
    paint("active/24/drive-symbolic", "black");
    icon->setProperty("rendering", 1);
    ASSERT_TRUE(shows("drive-symbolic", QColor("#123456")));
    icon->setProperty("iconState", 1);
    ASSERT_TRUE(shows("drive-symbolic", QColor("#876543")));
    QIcon::setFallbackThemeName("hicolor");
  }
}

TEST_F(QmlSmoke, IconPalette_ReadsCurrentValuesDuringAppearanceNotification) {
  EnvGuard guard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const auto path = dir.filePath("appearance.toml");
  writeAppearance(path);
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toLocal8Bit());
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    Item {
        property HnIconPalette subject: HnIconPalette {}
        property color observed
        property int notifications: 0
        function reload() { HnAppearance.reload() }
        Connections {
            target: HnAppearance
            function onAppearanceChanged() {
                observed = subject.colors.Highlight
                notifications++
            }
        }
    }
  )",
                    QUrl());
  std::unique_ptr<QObject> object(component.create());
  ASSERT_TRUE(object) << component.errorString().toStdString();
  auto* subject = object->property("subject").value<QObject*>();
  ASSERT_TRUE(subject);
  auto colors = [&] { return subject->property("colors").toMap(); };
  const auto original = colors();
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reload"));
  EXPECT_EQ(object->property("notifications").toInt(), 0);
  EXPECT_TRUE(original.isSharedWith(colors()));
  writeAppearance(path, "holonight-light", "cyan");
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reload"));
  const auto updated = colors();
  EXPECT_NE(original.value("Highlight"), updated.value("Highlight"));
  EXPECT_EQ(object->property("observed"), updated.value("Highlight"));
  writeAppearance(path, "holonight-light", "cyan", "Inter", 12, HoloNight::Config::ShapeStyle::Inherit, 1.5);
  ASSERT_TRUE(QMetaObject::invokeMethod(object.get(), "reload"));
  EXPECT_EQ(object->property("notifications").toInt(), 2);
  EXPECT_EQ(colors(), updated);
}

TEST_F(QmlSmoke, IconPalette_InheritedAndLocalOverridesPreserveTabFocusAndAccessibility) {
  QQmlComponent component(&engine_);
  component.setData(R"(
    import QtQuick
    import Holonight.Core
    import Holonight.Controls
    Window {
        width: 200
        height: 100
        palette.windowText: "#80445566"
        property alias button: button
        HnIconButton {
            id: button
            icon.source: "qrc:/qt/qml/Holonight/Controls/assets/edit.svg"
            Accessible.name: "Edit"
            readonly property bool accessibleButton: Accessible.role === Accessible.Button && Accessible.name === "Edit"
            function setLocal() { palette.windowText = "transparent" }
        }
        function setInherited() { palette.windowText = "#408899aa" }
    }
  )",
                    QUrl());
  std::unique_ptr<QObject> root(component.create());
  ASSERT_TRUE(root) << component.errorString().toStdString();
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window);
  auto* button = root->property("button").value<QQuickItem*>();
  ASSERT_TRUE(button);
  auto* icon = button->findChild<QObject*>("hnIconButtonIcon");
  ASSERT_TRUE(icon);
  window->show();
  button->forceActiveFocus(Qt::TabFocusReason);
  const auto size = button->size();
  auto color = [&] { return icon->property("resolvedColor").value<QColor>(); };
  EXPECT_EQ(color(), QColor("#80445566"));
  ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "setInherited"));
  EXPECT_EQ(color(), QColor("#408899aa"));
  ASSERT_TRUE(QMetaObject::invokeMethod(button, "setLocal"));
  EXPECT_EQ(color(), QColor(Qt::transparent));
  EXPECT_EQ(size, button->size());
  EXPECT_TRUE(button->property("accessibleButton").toBool());
  EXPECT_EQ(window->activeFocusItem(), button);
  EXPECT_TRUE(button->property("visualFocus").toBool());
}

TEST_F(QmlSmoke, HnIcon_RevisionObserversSurviveConsumerAndEngineTeardown) {
  const auto paths = QIcon::fallbackSearchPaths();
  const auto restore = qScopeGuard([&] { QIcon::setFallbackSearchPaths(paths); });
  QTemporaryDir fallback;
  ASSERT_TRUE(fallback.isValid());
  QQmlComponent observer(&engine_);
  observer.setData(R"(
    import QtQuick
    import Holonight.Core
    QtObject {
      readonly property QtObject provider: HnIconProvider
      readonly property int sample: HnIconProvider.themeRevision
    })",
                   QUrl{});
  ASSERT_TRUE(observer.isReady()) << observer.errorString().toStdString();
  const std::unique_ptr<QObject> binding(observer.create());
  ASSERT_TRUE(binding);
  auto* provider = binding->property("provider").value<QObject*>();
  ASSERT_NE(provider, nullptr);
  QSignalSpy revisions(provider, SIGNAL(themeRevisionChanged()));
  ASSERT_TRUE(revisions.isValid());
  auto* timer = provider->findChild<QTimer*>();
  ASSERT_NE(timer, nullptr);
  EXPECT_EQ(timer->interval(), 200);
  QSignalSpy polls(timer, &QTimer::timeout);
  for (int cycle = 0; cycle < 100; ++cycle) {
    QQmlEngine other;
    other.setImportPathList(engine_.importPathList());
    QQmlComponent component(&other);
    component.setData(R"(
      import QtQuick
      import Holonight.Core
      import Holonight.Controls
      HnIcon {
        asynchronous: true
        source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"
        readonly property QtObject provider: HnIconProvider
      })",
                      QUrl{});
    ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
    for (int instance = 0; instance < 2; ++instance) {
      const std::unique_ptr<QObject> icon(component.create());
      ASSERT_TRUE(icon);
      EXPECT_NE(icon->property("provider").value<QObject*>(), provider);
      ASSERT_TRUE(icon->setProperty("visible", false));
      ASSERT_TRUE(icon->setProperty("visible", true));
    }
  }
  ASSERT_TRUE(polls.wait(1000));
  revisions.clear();
  const int previous = binding->property("sample").toInt();
  QIcon::setFallbackSearchPaths({fallback.path()});
  ASSERT_TRUE(polls.wait(1000));
  EXPECT_EQ(revisions.size(), 1);
  EXPECT_EQ(binding->property("sample").toInt(), previous + 1);
  ASSERT_TRUE(polls.wait(1000));
  EXPECT_EQ(revisions.size(), 1);
}
