// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "frame_wait.h"
#include "rendering_matrix.h"

#include <QQmlIncubationController>
#include <QThread>

#include <atomic>

namespace {
void geometry(QQuickItem* item, int width, int& wrapped) {
  ASSERT_EQ(item->thread(), qApp->thread());
  if (!item->isVisible()) {
    return;
  }
  if (auto* leading = item->property("leadingItem").value<QQuickItem*>()) {
    const auto bounds = leading->mapRectToItem(item, leading->boundingRect());
    EXPECT_TRUE(item->boundingRect().contains(bounds));
    EXPECT_GT(bounds.width(), 0);
  }
  if (item->property("stacked").toBool()) {
    auto* control = item->property("controlItem").value<QQuickItem*>();
    ASSERT_TRUE(control);
    EXPECT_EQ(control->width(), item->width());
    EXPECT_EQ(control->mapToItem(item, QPointF()).x(), 0);
  }
  if (item->objectName() == "settingsRowDivider") {
    EXPECT_EQ(item->width(), width);
    EXPECT_EQ(item->y() + item->height(), item->parentItem()->height());
  }
  if (item->property("lineCount").toInt() > 1) {
    ++wrapped;
    EXPECT_LE(item->property("contentHeight").toReal(), item->height() + 1);
    EXPECT_FALSE(item->property("truncated").toBool());
  }
  for (auto* child : item->childItems()) {
    geometry(child, width, wrapped);
  }
}

void settle(QQuickWindow* window) {
  // Fusion adjusts indicator opacity with window activation and handle
  // gradients with hover. Match both states before comparing pixels.
  for (auto* item : window->findChildren<QQuickItem*>()) {
    if (item->metaObject()->indexOfProperty("hoverEnabled") >= 0) {
      item->setProperty("hoverEnabled", false);
    }
  }
  window->show();
  window->requestActivate();
  ASSERT_TRUE(QTest::qWaitForWindowActive(window));
  ASSERT_TRUE(waitForFrame(window));
  ASSERT_TRUE(waitForFrame(window));
}

void exercise(const QString& workload) {
  QQmlEngine engine;
  engine.addImportPath(QStringLiteral(HOLONIGHT_QML_IMPORT_PATH));
  QSignalSpy warnings(&engine, &QQmlEngine::warnings);
  QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(RESIZE_FIXTURE)));
  std::atomic<bool> threaded = false;
  auto create = [&](int width) {
    return std::unique_ptr<QObject>(
        component.createWithInitialProperties({{"workload", workload}, {"initialWidth", width}}));
  };
  auto root = create(760);
  ASSERT_TRUE(root) << component.errorString().toStdString();
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window);
  QObject::connect(
      window, &QQuickWindow::beforeSynchronizing, window,
      [&] { threaded = QThread::currentThread() != engine.thread(); }, Qt::DirectConnection);
  auto* panel = window->findChild<QQuickItem*>("panel");
  ASSERT_TRUE(panel);
  ASSERT_NO_FATAL_FAILURE(settle(window));
  QPointer<QQuickItem> editor = window->findChild<QQuickItem*>("editor");
  QPointer<QQuickItem> toggle = window->findChild<QQuickItem*>("toggle");
  ASSERT_TRUE(editor && toggle);
  qsizetype warm_count = 0;
  const auto height = panel->property("contentHeight");
  QVariant narrow_height;
  for (int width : {560, 360, 760}) {
    SCOPED_TRACE(width);
    panel->setWidth(width);
    ASSERT_NO_FATAL_FAILURE(settle(window));
    int wrapped = 0;
    geometry(panel, width, wrapped);
    EXPECT_GT(wrapped, 0);
    auto actual = window->grabWindow();
    auto fresh = create(width);
    ASSERT_TRUE(fresh);
    auto* reference = qobject_cast<QQuickWindow*>(fresh.get());
    ASSERT_NO_FATAL_FAILURE(settle(reference));
    if (width == 360) {
      narrow_height = reference->findChild<QQuickItem*>("panel")->property("contentHeight");
    }
    ASSERT_FALSE(actual.isNull());
    // Mesa may round the Fusion slider gradient by one RGB level along
    // its length at fractional DPR. Keep software comparisons exact.
    const int limit = qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") == "Fusion" ? actual.width() * 2 : 64;
    EXPECT_TRUE(RenderingMatrix::matchingPixels(actual, reference->grabWindow(), threaded.load(), limit));
  }
  EXPECT_EQ(height, panel->property("contentHeight"));
  window->requestActivate();
  ASSERT_TRUE(QTest::qWaitForWindowActive(window));
  ASSERT_TRUE(editor && toggle);
  editor->forceActiveFocus(Qt::TabFocusReason);
  editor->setProperty("text", "Edited workspace");
  ASSERT_TRUE(QMetaObject::invokeMethod(editor, "select", Q_ARG(int, 1), Q_ARG(int, 5)));
  toggle->setProperty("checked", false);
  for (int i = 1; i <= 80; ++i) {
    panel->setWidth(360 + (20 * qAbs((i % 40) - 20)));
    ASSERT_TRUE(waitForFrame(window));
    ASSERT_TRUE(editor && toggle);
    EXPECT_TRUE(editor->hasActiveFocus());
    EXPECT_EQ(editor->property("text").toString(), "Edited workspace");
    EXPECT_EQ(editor->property("selectedText").toString(), "dite");
    EXPECT_EQ(editor->property("cursorPosition").toInt(), 5);
    EXPECT_FALSE(toggle->property("checked").toBool());
    // First focus and selection can lazily create scene objects.
    if (i == 40) {
      warm_count = window->findChildren<QObject*>().size();
    }
    if (i % 40 == 20) {
      // A threaded swap may still belong to the preceding width. Wait for
      // the same wrapping and scroll extent as the freshly built narrow panel.
      ASSERT_TRUE(QTest::qWaitFor([&] { return panel->property("contentHeight") == narrow_height; }));
      const auto range = qMax(0.0, panel->property("contentHeight").toReal() - panel->height());
      panel->setProperty("contentY", range);
      ASSERT_TRUE(waitForFrame(window));
      EXPECT_TRUE(panel->property("atYEnd").toBool());
      EXPECT_LE(editor->mapToItem(panel, QPointF(0, editor->height())).y(), panel->height() + 1);
      panel->setProperty("contentY", 0);
    }
  }
  EXPECT_EQ(height, panel->property("contentHeight"));
  EXPECT_LE(window->findChildren<QObject*>().size(), warm_count);
  if (qEnvironmentVariable("QSG_RENDER_LOOP") == "threaded") {
    EXPECT_TRUE(threaded.load());
    EXPECT_EQ(window->rendererInterface()->graphicsApi(), QSGRendererInterface::OpenGL);
  }
  panel->setWidth(360);
  root.reset();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  EXPECT_FALSE(editor || toggle);
  EXPECT_TRUE(warnings.isEmpty());
}

TEST(QuickResize, DeferredLoaderTeardown) {
  QQmlEngine engine;
  engine.addImportPath(QStringLiteral(HOLONIGHT_QML_IMPORT_PATH));
  QSignalSpy warnings(&engine, &QQmlEngine::warnings);
  QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(RESIZE_FIXTURE)));
  std::unique_ptr<QObject> root(component.create());
  ASSERT_TRUE(root);
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  ASSERT_TRUE(window);
  engine.setIncubationController(window->incubationController());
  auto* panel = window->findChild<QQuickItem*>("panel");
  ASSERT_TRUE(panel);
  QQuickItem* loader = nullptr;
  for (auto* item : panel->findChildren<QQuickItem*>()) {
    if (item->inherits("QQuickLoader")) {
      loader = item;
      break;
    }
  }
  ASSERT_TRUE(loader && loader->inherits("QQuickLoader"));
  loader->setProperty("active", false);
  loader->setProperty("asynchronous", true);
  loader->setProperty("active", true);
  ASSERT_GT(engine.incubationController()->incubatingObjectCount(), 0);
  panel->setWidth(360);
  root.reset();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  EXPECT_TRUE(warnings.isEmpty());
}

TEST(QuickResize, LayoutAndState) {
  RenderingMatrix::run([] {
    for (const auto* workload : {"standard", "forms", "settings"}) {
      SCOPED_TRACE(workload);
      ASSERT_NO_FATAL_FAILURE(exercise(workload));
    }
  });
}
}  // namespace
