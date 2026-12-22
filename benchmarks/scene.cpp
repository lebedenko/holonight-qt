// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QAbstractEventDispatcher>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTimer>

#include <iostream>
#include <map>

namespace {
class IdleEvents : public QObject {
 public:
  int timers = 0;
  bool eventFilter(QObject*, QEvent* event) override {
    timers += event->type() == QEvent::Timer;
    return false;
  }
};

void idle(QQuickWindow* window, QJsonObject& result) {
  QEventLoop loop;
  const bool smoke = qEnvironmentVariableIsSet("PERF_SMOKE");
  QTimer::singleShot(smoke ? 100 : 5000, &loop, &QEventLoop::quit);
  loop.exec();
  IdleEvents events;
  int frames = 0;
  int wakes = 0;
  qApp->installEventFilter(&events);
  QObject::connect(window, &QQuickWindow::frameSwapped, &loop, [&] { ++frames; });
  QObject::connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::awake, &loop, [&] { ++wakes; });
  std::cout << "idle" << std::endl;
  QTimer::singleShot(smoke ? 300 : 30000, Qt::PreciseTimer, &loop, &QEventLoop::quit);
  loop.exec();
  result["frames"] = frames;
  result["timer_events"] = events.timers;
  result["dispatcher_awake"] = wakes;
}

void findImages(QQuickItem* item, QList<QQuickItem*>& images) {
  if (item->objectName() == "hnDeferredIconImage") images.append(item);
  for (auto* child : item->childItems()) findImages(child, images);
}

void publish(const QJsonObject& result) {
  std::cout << QJsonDocument(result).toJson(QJsonDocument::Compact).constData() << std::endl;
  if (!qEnvironmentVariableIsSet("PERF_DIAGNOSTIC")) std::cin.get();
}

void interact(QQuickWindow* window, QJsonObject& result, int count) {
  QEventLoop loop;
  QObject::connect(window, &QQuickWindow::frameSwapped, &loop, &QEventLoop::quit);
  QJsonArray intervals;
  QJsonArray calls;
  const auto before = window->findChildren<QObject*>().size();
  for (int i = 0; i < count; ++i) {
    QElapsedTimer timer;
    timer.start();
    if (!QMetaObject::invokeMethod(window, "step", Q_ARG(int, i))) qFatal("Missing step");
    calls.append(timer.nsecsElapsed() / 1000);
    window->update();
    loop.exec();
    intervals.append(timer.nsecsElapsed() / 1000);
  }
  result["steps"] = count;
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  result["object_delta"] = window->findChildren<QObject*>().size() - before;
  result["frame_us"] = intervals;
  result["step_us"] = calls;
}

void checkSurface(QQuickWindow* window) {
  if (!window->property("matches").toBool()) qFatal("Surface geometry mismatch");
  const auto image = window->grabWindow();
  const int half = image.width() / 2;
  if (image.isNull() || image.copy(0, 0, half, image.height()) != image.copy(half, 0, half, image.height()))
    qFatal("Surface pixels differ");
}

void measure(QJsonObject& result, QElapsedTimer& timer) {
  const auto args = QCoreApplication::arguments();
  const auto mode = args.at(1);
  const auto url = QUrl::fromLocalFile(args.at(2));
  auto engine_start = timer.nsecsElapsed();
  QQmlEngine engine;
  auto start = timer.nsecsElapsed();
  result["engine_us"] = (start - engine_start) / 1000;
  QQmlComponent component(&engine, url);
  const auto compiled = timer.nsecsElapsed();
  result["compile_us"] = (compiled - start) / 1000;
  std::unique_ptr<QObject> root(component.create());
  auto* window = qobject_cast<QQuickWindow*>(root.get());
  if (!window) qFatal("%s", qPrintable(component.errorString()));
  result["create_us"] = (timer.nsecsElapsed() - compiled) / 1000;
  QEventLoop loop;
  QObject::connect(window, &QQuickWindow::frameSwapped, &loop, &QEventLoop::quit);
  window->show();
  loop.exec();
  result["first_frame_us"] = timer.nsecsElapsed() / 1000;
  result["style"] = QQuickStyle::name();
  result["backend"] = static_cast<int>(window->rendererInterface()->graphicsApi());
  QList<QObject*> readers;
  for (auto* child : qApp->findChildren<QObject*>())
    if (child->inherits("Holonight::AppearanceReader")) readers.append(child);
  result["readers"] = readers.size();
  std::map<QString, std::unique_ptr<QSignalSpy>> spies;
  if (readers.size() == 1)
    for (const auto* signal : {SIGNAL(appearanceChanged()), SIGNAL(shapeChanged()), SIGNAL(paletteChanged())})
      spies[QString(signal + 1).split("(").first()] = std::make_unique<QSignalSpy>(readers.first(), signal);
  if (window->property("changes").isValid()) window->setProperty("changes", 0);
  if (mode == "idle") idle(window, result);
  if (mode == "rendering" && url.fileName() == "buttonsFocus.qml") {
    interact(window, result, qEnvironmentVariableIsSet("PERF_SMOKE") ? 6 : 199);
    if (window->property("changes").toInt() != result["steps"].toInt()) qFatal("Missing visual focus transition");
  } else if (mode == "rendering" || mode == "surfaces" || url.fileName() == "popup.qml")
    interact(window, result, mode == "memory" ? 2 : qEnvironmentVariableIsSet("PERF_SMOKE") ? 6 : 120);
  if (mode == "icons") {
    QList<QQuickItem*> images;
    findImages(window->contentItem(), images);
    if (url.fileName() == "async.qml" && images.size() != 100) qFatal("Expected 100 images");
    for (auto* image : images) {
      while (image->property("status").toInt() == 2) QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
      if (image->property("status").toInt() != 1) qFatal("Icon failed");
    }
    window->update();
    loop.exec();
    result["icons_frame_us"] = timer.nsecsElapsed() / 1000;
    result["deferred_images"] = images.size();
  }
  if (mode == "surfaceCheck") checkSurface(window);
  if (mode == "appearance" || mode == "surfaceCheck") {
    std::cout << "reload" << std::endl;
    std::cin.get();
    timer.restart();
    if (!QMetaObject::invokeMethod(window, "reload")) qFatal("Missing reload");
    result["reload_us"] = timer.nsecsElapsed() / 1000;
    window->update();
    loop.exec();
    if (mode == "surfaceCheck") {
      checkSurface(window);
      if (!window->property("updated").toBool()) qFatal("Missing appearance update");
    }
    result["propagation_us"] = timer.nsecsElapsed() / 1000;
  }
  for (auto& [key, spy] : spies) result[key] = spy->count();
  for (const auto* name : {"created", "destroyed", "changes", "resolutions", "paths", "deliveries"}) {
    if (window->property(name).isValid()) result[name] = window->property(name).toInt();
  }
  if (mode != "memory") publish(result);
}
}  // namespace

void profileScene(QJsonObject& result, QElapsedTimer& timer) {
  if (QCoreApplication::arguments().at(1) == "memory") {
    const int cycles = qEnvironmentVariableIsSet("PERF_SMOKE") ? 6 : 25;
    for (int i = 0; i < cycles; ++i) {
      timer.restart();
      measure(result, timer);
      QCoreApplication::processEvents();
      QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      std::cout << "cycle" << std::endl;
      std::cin.get();
    }
    result.remove("first_frame_us");
    publish(result);
  } else {
    measure(result, timer);
  }
}
