// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "frame_wait.h"
#include "qml_smoke_support.h"

#include <QQmlExpression>
#include <QThread>
#include <QtQuick/private/qquickimage_p.h>

#include <atomic>

namespace {
QVariant evaluate(QObject* root, const QString& code) {
  QQmlExpression expression(qmlContext(root), root, code);
  auto value = expression.evaluate();
  EXPECT_FALSE(expression.hasError()) << expression.error().toString().toStdString();
  return value;
}

QQuickItem* rowAt(QObject* view, int index) {
  QQuickItem* row = nullptr;
  EXPECT_TRUE(QMetaObject::invokeMethod(view, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, index)));
  return row;
}

void inspectTree(QQuickItem* item, QList<QPointer<QQuickItem>>& observed) {
  EXPECT_EQ(item->thread(), qApp->thread());
  observed.append(item);
  for (auto* child : item->childItems()) {
    inspectTree(child, observed);
  }
}

void checkRow(QQuickItem* row, int index, const QString& workload) {
  SCOPED_TRACE(index);
  const bool enabled = index % 7 != 4;
  const bool selected = index == 2 || index == 503;
  EXPECT_EQ(row->property("index").toInt(), index);
  EXPECT_EQ(row->isEnabled(), enabled);
  EXPECT_EQ(row->property("highlighted").toBool(), selected);
  for (const auto* key : {"hovered", "pressed", "down", "visualFocus"}) {
    EXPECT_FALSE(row->property(key).toBool()) << key;
  }
  if (index != 1) {
    EXPECT_FALSE(row->hasActiveFocus());
  }
  const auto title = index == 503 ? QStringLiteral("Changed") : QStringLiteral("Row %1").arg(index);
  EXPECT_EQ(row->property("text").toString(), title);
  const bool standard = workload == "standard";
  if (standard && qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == "Fusion") {
    return;
  }
  const auto foreground = row->property("contentForeground").value<QColor>();
  ASSERT_TRUE(foreground.isValid());
  const auto* role = selected ? "onPrimary" : "textPrimary";
  if (!enabled) {
    role = "textDisabled";
  }
  EXPECT_EQ(foreground, evaluate(row, QStringLiteral("controlColors.colors.") + role).value<QColor>());
  if (standard) {
    auto* label = row->findChild<QQuickItem*>("hnItemDelegateLabel");
    ASSERT_TRUE(label);
    EXPECT_EQ(label->property("color").value<QColor>(), foreground);
    EXPECT_EQ(label->property("text").toString(), title);
    return;
  }
  EXPECT_EQ(row->property("selected").toBool(), selected);
  EXPECT_EQ(row->property("title").toString(), title);
  EXPECT_EQ(row->property("subtitle").toString(), QStringLiteral("Detail %1").arg(index));
  auto* subtitle = row->findChild<QQuickItem*>("hnListDelegateSubtitle");
  ASSERT_TRUE(subtitle);
  EXPECT_EQ(subtitle->property("color"), row->property("mutedForeground"));
  if (selected || !enabled) {
    EXPECT_EQ(row->property("secondaryForeground"), foreground);
    EXPECT_EQ(row->property("mutedForeground"), foreground);
  }
  if (workload != "rich") {
    return;
  }
  EXPECT_EQ(row->property("metadata").toString(), QStringLiteral("ID %1").arg(index));
  auto* icon = row->property("leadingItem").value<QQuickItem*>();
  ASSERT_TRUE(icon);
  EXPECT_EQ(icon->property("source").toUrl().fileName(), index % 2 == 0 ? "folder.svg" : "edit.svg");
  EXPECT_EQ(icon->property("resolvedColor"), foreground);
  auto* image = icon->findChild<QQuickImage*>();
  ASSERT_TRUE(image);
  ASSERT_TRUE(QTest::qWaitFor([&] { return image->status() == QQuickImage::Ready; }));
  auto* action = row->property("trailingItem").value<QQuickItem*>();
  EXPECT_EQ(action != nullptr, index % 3 != 0);
  if (action != nullptr && enabled) {
    auto* window = row->window();
    window->setProperty("target", -1);
    ASSERT_TRUE(QMetaObject::invokeMethod(action, "click"));
    EXPECT_EQ(window->property("target").toInt(), index);
  }
}

bool matchingPixels(const QImage& image, const QImage& reference, bool threaded) {
  if (image == reference) {
    return true;
  }
  if (!threaded || image.size() != reference.size()) {
    return false;
  }
  // Mesa can round a few antialiased corner samples differently across batches.
  int differences = 0;
  for (int line = 0; line < image.height(); ++line) {
    for (int column = 0; column < image.width(); ++column) {
      const auto actual = image.pixel(column, line);
      const auto expected = reference.pixel(column, line);
      if (actual == expected) {
        continue;
      }
      ++differences;
      if (differences > 64 || qAlpha(actual) != qAlpha(expected) || std::abs(qRed(actual) - qRed(expected)) > 1 ||
          std::abs(qGreen(actual) - qGreen(expected)) > 1 || std::abs(qBlue(actual) - qBlue(expected)) > 1) {
        return false;
      }
    }
  }
  return true;
}

void traverse(const QString& workload, bool reuse, QList<QImage>& reference) {
  QQmlEngine engine;
  engine.addImportPath(QStringLiteral(HOLONIGHT_QML_IMPORT_PATH));
  QSignalSpy warnings(&engine, &QQmlEngine::warnings);
  QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(RECYCLING_FIXTURE)));
  std::atomic<bool> threaded = false;
  QVariantMap properties{{"recycling", reuse}, {"workload", workload}, {"asyncIcons", true}};
  // At 16 pt the two lines can exceed the benchmark's fixed 48-unit row.
  if (workload == "shared" && QGuiApplication::font().pointSize() == 16) {
    properties.insert("pitch", 72);
  }
  std::unique_ptr<QObject> root(component.createWithInitialProperties(properties));
  ASSERT_TRUE(root) << component.errorString().toStdString();
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window);
  auto* view = window->property("view").value<QQuickItem*>();
  ASSERT_TRUE(view);
  QObject::connect(
      window, &QQuickWindow::beforeSynchronizing, window,
      [&] { threaded = QThread::currentThread() != engine.thread(); }, Qt::DirectConnection);
  window->show();
  window->requestActivate();
  ASSERT_TRUE(QTest::qWaitForWindowActive(window));
  ASSERT_TRUE(waitForFrame(window));
  const int pitch = window->property("pitch").toInt();
  auto* selected = rowAt(view, 2);
  ASSERT_TRUE(selected);
  selected->forceActiveFocus(Qt::TabFocusReason);
  ASSERT_TRUE(selected->hasActiveFocus());
  const QPoint point(200, (pitch * 2) + (pitch / 2));
  QTest::mouseMove(window, point);
  EXPECT_TRUE(selected->property("hovered").toBool());
  QTest::mousePress(window, Qt::LeftButton, {}, point);
  EXPECT_TRUE(selected->property("pressed").toBool());
  QTest::mouseRelease(window, Qt::LeftButton, {}, point);
  QTest::mouseMove(window, QPoint(-20, -20));
  view->setProperty("currentIndex", 1);
  auto* cursor = rowAt(view, 1);
  ASSERT_TRUE(cursor);
  cursor->forceActiveFocus(Qt::OtherFocusReason);
  EXPECT_TRUE(selected->property("highlighted").toBool());
  if (workload != "standard") {
    EXPECT_FALSE(cursor->property("selected").toBool());
  }

  QList<QPointer<QQuickItem>> observed;
  int frame = 0;
  for (int first : {0, 6, 16, 502, 496, 24, 0, 16, 0}) {
    SCOPED_TRACE(first);
    view->setProperty("contentY", first * pitch);
    ASSERT_TRUE(waitForFrame(window));
    if (first == 502) {
      evaluate(window, "rows.set(503, {caption:'Changed', chosen:true})");
    }
    ASSERT_TRUE(waitForFrame(window));
    EXPECT_EQ(view->property("contentY").toInt(), first * pitch);
    for (int i = first; i < first + ((600 + pitch - 1) / pitch); ++i) {
      auto* row = rowAt(view, i);
      ASSERT_TRUE(row);
      checkRow(row, i, workload);
    }
    ASSERT_TRUE(waitForFrame(window));
    auto image = window->grabWindow();
    ASSERT_FALSE(image.isNull());
    if (reuse) {
      EXPECT_TRUE(matchingPixels(image, reference.at(frame), threaded.load())) << frame;
    } else {
      reference.append(image);
    }
    ++frame;
    EXPECT_LE(window->property("live").toInt(), 32);
    if (first == 16) {
      inspectTree(view, observed);
    }
  }
  EXPECT_EQ(window->property("pooled").toInt() > 0, reuse);
  EXPECT_EQ(window->property("reused").toInt() > 0, reuse);
  EXPECT_EQ(window->property("reassigned").toInt() > 0, reuse);
  if (!reuse) {
    EXPECT_GT(window->property("destroyed").toInt(), 0);
  }
  if (qEnvironmentVariable("QSG_RENDER_LOOP") == "threaded" && qEnvironmentVariable("QT_QUICK_BACKEND") == "rhi") {
    EXPECT_TRUE(threaded.load());
  }
  root.reset();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  for (const auto& item : observed) {
    EXPECT_TRUE(item.isNull());
  }
  EXPECT_TRUE(warnings.isEmpty());
}

TEST(DelegateRendering, Recycling) {
  // Keep glyph rasterization independent of scene graph batching on threaded OpenGL.
  const auto text = QQuickWindow::textRenderType();
  if (qEnvironmentVariable("QT_QUICK_BACKEND") == "rhi") {
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
  }
  const auto direction = QGuiApplication::layoutDirection();
  const auto font = QGuiApplication::font();
  const auto restore = qScopeGuard([&] {
    QQuickWindow::setTextRenderType(text);
    QGuiApplication::setLayoutDirection(direction);
    QGuiApplication::setFont(font);
  });
  SmokeSupport::EnvGuard guard{"HOLONIGHT_APPEARANCE_FILE"};
  QTemporaryDir temp;
  ASSERT_TRUE(temp.isValid());
  for (const auto* scheme : {"holonight-dark", "holonight-light", "holonight-frost"}) {
    SCOPED_TRACE(scheme);
    for (int size : {10, 16}) {
      SCOPED_TRACE(size);
      const auto path = temp.filePath(QStringLiteral("%1-%2.toml").arg(scheme).arg(size));
      qputenv("HOLONIGHT_APPEARANCE_FILE", path.toUtf8());
      SmokeSupport::writeAppearance(path, scheme, "blue", "Inter", size);
      QGuiApplication::setFont(QFont("Inter", size));
      for (auto layout : {Qt::LeftToRight, Qt::RightToLeft}) {
        SCOPED_TRACE(layout);
        QGuiApplication::setLayoutDirection(layout);
        for (const auto* workload : {"standard", "shared", "rich"}) {
          SCOPED_TRACE(workload);
          QList<QImage> reference;
          ASSERT_NO_FATAL_FAILURE(traverse(workload, false, reference));
          ASSERT_NO_FATAL_FAILURE(traverse(workload, true, reference));
        }
      }
    }
  }
}
}  // namespace
