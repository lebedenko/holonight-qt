// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QSet>

#include <ctime>
#include <memory>

namespace {
double cpuTime() {
  timespec now{};
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &now);
  return now.tv_sec * 1e6 + now.tv_nsec / 1e3;
}

QJsonObject memory() {
  QFile file("/proc/self/smaps_rollup");
  if (!file.open(QIODevice::ReadOnly)) qFatal("Cannot sample memory");
  int pss = 0;
  int private_pages = 0;
  for (const auto& line : file.readAll().split('\n')) {
    if (line.startsWith("Pss:")) pss = line.simplified().split(' ').at(1).toInt();
    if (line.startsWith("Private_Clean:") || line.startsWith("Private_Dirty:"))
      private_pages += line.simplified().split(' ').at(1).toInt();
  }
  return {{"private_kib", private_pages}, {"pss_kib", pss}};
}

struct Scene {
  int items = 0;
  int controls = 0;
  int deferred = 0;
  QList<QQuickItem*> images;
  QSet<QUrl> sources;

  void visit(QQuickItem* item) {
    ++items;
    if (item->objectName() == "subject" || item->objectName() == "hnIconButtonIcon") ++controls;
    if (item->objectName() == "hnDeferredIconImage") ++deferred;
    if (item->inherits("QQuickImage") && !item->property("source").toUrl().isEmpty()) {
      images.append(item);
      sources.insert(item->property("source").toUrl());
    }
    for (auto* child : item->childItems()) visit(child);
  }

  void ready(bool named) const {
    for (auto* image : images) {
      while (image->property("status").toInt() == 2) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
      if (image->property("status").toInt() != 1) qFatal("Icon failed");
      if (named) {
        const auto* icon = image->parentItem();
        if (icon->property("resolvedName").toString() != icon->property("name").toString())
          qFatal("Named request resolved to different artwork");
      }
    }
  }
};
}  // namespace

void measureCreation(QJsonObject& result, QElapsedTimer& timer) {
  const auto args = QCoreApplication::arguments();
  const auto url = QUrl::fromLocalFile(args.at(2));
  const bool named = url.fileName().startsWith("named");
  if (named) {
    QIcon::setThemeSearchPaths({url.adjusted(QUrl::RemoveFilename).toLocalFile()});
    QIcon::setThemeName("Fixture");
  }
  const auto start = timer.nsecsElapsed();
  QQmlEngine engine;
  const auto engine_done = timer.nsecsElapsed();
  QQmlComponent component(&engine, url);
  const auto compiled = timer.nsecsElapsed();
  if (!component.isReady()) qFatal("%s", qPrintable(component.errorString()));
  result["engine_us"] = (engine_done - start) / 1e3;
  result["compile_us"] = (compiled - engine_done) / 1e3;
  QString renderer = "software";
  QEventLoop loop;
  QQuickWindow window;
  window.resize(960, 720);
  QObject::connect(
      &window, &QQuickWindow::beforeRendering, &window,
      [&] {
        if (auto* context = QOpenGLContext::currentContext()) {
          const auto* name = context->functions()->glGetString(GL_RENDERER);
          QMetaObject::invokeMethod(
              &loop, [&, value = QString::fromLatin1(reinterpret_cast<const char*>(name))] { renderer = value; });
        }
      },
      Qt::DirectConnection);
  QObject::connect(&window, &QQuickWindow::frameSwapped, &loop, &QEventLoop::quit);
  QJsonArray cycles;
  for (int i = 0; i < args.at(3).toInt(); ++i) {
    QJsonObject row;
    const auto cpu = cpuTime();
    const auto begin = timer.nsecsElapsed();
    std::unique_ptr<QObject> page(component.beginCreate(engine.rootContext()));
    auto* item = qobject_cast<QQuickItem*>(page.get());
    if (!item) qFatal("%s", qPrintable(component.errorString()));
    item->setParentItem(window.contentItem());
    item->setSize(window.size());
    component.completeCreate();
    const auto created = timer.nsecsElapsed();
    row["create_us"] = (created - begin) / 1e3;
    row["create_cpu_us"] = cpuTime() - cpu;
    if (!i) {
      window.show();
      loop.exec();
      result["first_us"] = timer.nsecsElapsed() / 1e3;
    }
    Scene scene;
    scene.visit(item);
    scene.ready(named);
    if (!i) {
      window.update();
      loop.exec();
      result["ready_us"] = timer.nsecsElapsed() / 1e3;
      result["cpu_us"] = cpuTime();
      result["live"] = memory();
      result["renderer"] = renderer;
      result["style"] = QQuickStyle::name();
      result["screen"] = window.screen()->name();
      result["scale"] = window.devicePixelRatio();
    }
    row["items"] = scene.items;
    row["controls"] = scene.controls;
    row["images"] = scene.images.size();
    row["distinct"] = scene.sources.size();
    row["deferred"] = scene.deferred;
    const auto capture = [&] {
      if (!i && qEnvironmentVariableIsSet("P2_CAPTURE") &&
          !window.grabWindow().save(qEnvironmentVariable("P2_CAPTURE")))
        qFatal("Capture failed");
    };
    if (auto* popup = item->findChild<QObject*>("popup")) {
      for (const auto* key : {"open_us", "reopen_us"}) {
        const auto before = timer.nsecsElapsed();
        QMetaObject::invokeMethod(popup, "open");
        if (!popup->property("opened").toBool()) qFatal("Popup did not open");
        row[key] = (timer.nsecsElapsed() - before) / 1e3;
        if (!row.contains("reopen_us")) capture();
        QMetaObject::invokeMethod(popup, "close");
        if (popup->property("visible").toBool()) qFatal("Popup did not close");
      }
    } else {
      capture();
    }
    const QPointer<QQuickItem> guard(item);
    const auto end = timer.nsecsElapsed();
    page.reset();
    const auto deleted = timer.nsecsElapsed();
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    row["destroy_us"] = (deleted - end) / 1e3;
    row["drain_us"] = (timer.nsecsElapsed() - deleted) / 1e3;
    row["destroyed"] = guard.isNull();
    row["remaining"] = window.contentItem()->findChildren<QObject*>().size();
    if (!i || i == 12 || i == 24) row["retained"] = memory();
    cycles.append(row);
  }
  result["cycles"] = cycles;
}
