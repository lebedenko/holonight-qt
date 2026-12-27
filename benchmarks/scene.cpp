// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "quick_resize.h"

#include <QAbstractEventDispatcher>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaProperty>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTimer>

#include <algorithm>
#include <ctime>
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

qint64 processMicros() {
  timespec now{};
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &now) != 0) {
    qFatal("Process clock failed");
  }
  return (now.tv_sec * 1000000) + (now.tv_nsec / 1000);
}

void recycle(QQuickWindow* window, QJsonObject& result) {
  auto* view = window->property("view").value<QQuickItem*>();
  if (view == nullptr || view->size() != QSizeF(800, 600) || view->property("count").toInt() != 1000) {
    qFatal("Invalid recycling viewport or model");
  }
  result["scale"] = window->devicePixelRatio();
  result["workload"] = window->property("workload").toString();
  result["reuse"] = view->property("reuseItems").toBool();
  result["initial"] = window->property("created").toInt();
  QEventLoop loop;
  QElapsedTimer timer;
  timer.start();
  qint64 previous = 0;
  QJsonArray frames;
  QJsonArray steps;
  bool pending = false;
  QObject::connect(window, &QQuickWindow::frameSwapped, &loop, [&] {
    // A compositor repaint can emit another swap before exec() returns.
    if (!pending) {
      return;
    }
    pending = false;
    const auto now = timer.nsecsElapsed();
    frames.append((now - previous) / 1000);
    previous = now;
    loop.quit();
  });
  const auto counters = {"created", "destroyed", "pooled", "reused", "reassigned"};
  for (int pass = 0; pass < 2; ++pass) {
    QJsonObject before;
    for (const auto* key : counters) {
      before[key] = window->property(key).toInt();
    }
    window->setProperty("peak", window->property("live"));
    frames = {};
    steps = {};
    const auto cpu = processMicros();
    const auto traversal = timer.nsecsElapsed();
    for (int i = 1; i <= 120; ++i) {
      const int position = 24 * std::min(i, 120 - i);
      const auto start = timer.nsecsElapsed();
      if (!QMetaObject::invokeMethod(window, "step", Q_ARG(int, position))) {
        qFatal("Missing step");
      }
      steps.append((timer.nsecsElapsed() - start) / 1000);
      pending = true;
      window->update();
      loop.exec();
      if (pending || frames.size() != i) {
        qFatal("Missing frame at step %d", i);
      }
      const auto actual = view->property("contentY").toReal();
      if (actual != position) {
        qFatal("Scroll position %f, expected %d", actual, position);
      }
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    result["elapsed_us"] = (timer.nsecsElapsed() - traversal) / 1000;
    result["cpu_us"] = processMicros() - cpu;
    for (const auto* key : counters) {
      result[key] = window->property(key).toInt() - before[key].toInt();
    }
    result[pass == 0 ? "warm_live" : "live"] = window->property("live").toInt();
  }
  result["peak"] = window->property("peak").toInt();
  result["frame_us"] = frames;
  result["step_us"] = steps;
}

void checkSurface(QQuickWindow* window) {
  if (!window->property("matches").toBool()) qFatal("Surface geometry mismatch");
  const auto image = window->grabWindow();
  const int half = image.width() / 2;
  if (image.isNull() || image.copy(0, 0, half, image.height()) != image.copy(half, 0, half, image.height()))
    qFatal("Surface pixels differ");
}

struct AppearanceDiagnostics {
  std::multimap<QString, std::unique_ptr<QSignalSpy>> counters;

  void observe(QQuickItem* item) {
    for (const auto* name : {"resolvedShape", "pathData", "sample", "_request", "semanticRadius"}) {
      const auto* meta = item->metaObject();
      const int index = meta->indexOfProperty(name);
      if (index < 0) continue;
      auto spy = std::make_unique<QSignalSpy>(item, meta->property(index).notifySignal());
      if (!spy->isValid()) qFatal("Invalid counter for %s", name);
      counters.emplace(name, std::move(spy));
    }
    for (auto* child : item->childItems()) observe(child);
  }
};

void inspectScene(QQuickItem* item, QJsonObject& result, QJsonArray* state) {
  for (const auto* name : {"pathData", "sample", "_request", "semanticRadius"}) {
    if (item->metaObject()->indexOfProperty(name) < 0) continue;
    result[name] = result[name].toInt() + 1;
    const bool icon = qstrcmp(name, "_request") == 0;
    if (icon) {
      if (item->property("hasError").toBool() || item->childItems().isEmpty() ||
          item->childItems().first()->property("status").toInt() != 1)
        qFatal("Icon failed");
    }
    if (state) {
      const auto value = item->property(icon ? "resolvedColor" : name);
      state->append(value.toString());
      if (qstrcmp(name, "pathData") == 0) state->append(item->property("fillColor").toString());
    }
  }
  for (auto* child : item->childItems()) inspectScene(child, result, state);
}

int countPalettes(QQuickItem* item) {
  const auto* colors = item->property("controlColors").value<QObject*>();
  int count = colors && colors->inherits("ControlPalette");
  for (auto* child : item->childItems()) count += countPalettes(child);
  return count;
}

void checkpoint(const char* stage) {
  std::cout << stage << std::endl;
  std::cin.get();
}

void measure(QJsonObject& result, QElapsedTimer& timer) {
  const auto args = QCoreApplication::arguments();
  const auto mode = args.at(1);
  const auto url = QUrl::fromLocalFile(args.at(2));
  if (mode == "footprint") checkpoint("application");
  auto engine_start = timer.nsecsElapsed();
  QQmlEngine engine;
  auto start = timer.nsecsElapsed();
  result["engine_us"] = (start - engine_start) / 1000;
  if (mode == "footprint") checkpoint("engine");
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
  if (mode == "quick-resize") {
    auto* panel = window->findChild<QQuickItem*>("panel");
    if (!panel) qFatal("Missing resize panel");
    QuickResize::measure(window, result, panel);
    publish(result);
    return;
  }
  if (mode == "recycling") {
    recycle(window, result);
    publish(result);
    return;
  }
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
  const bool profile = mode == "appearanceProfile";
  AppearanceDiagnostics diagnostics;
  if (profile) {
    if (readers.size() != 1) qFatal("Missing shared reader");
    spies["themeChanged"] = std::make_unique<QSignalSpy>(readers.first(), SIGNAL(themeChanged()));
    result["before"] = window->property("revision").toInt();
    result["initialScale"] = window->property("shapeScale").toDouble();
    if (qEnvironmentVariableIsSet("PERF_COUNTERS")) diagnostics.observe(window->contentItem());
  }
  if (profile || mode == "appearance" || mode == "surfaceCheck") {
    if (profile && qEnvironmentVariableIsSet("PERF_TARGET")) {
      QFile config(qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE"));
      const auto target = qgetenv("PERF_TARGET");
      if (!config.open(QIODevice::WriteOnly) || config.write(target) != target.size()) qFatal("Config write failed");
    } else {
      std::cout << "reload" << std::endl;
      std::cin.get();
    }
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
  if (profile) {
    result["after"] = window->property("revision").toInt();
    result["shapeScale"] = window->property("shapeScale").toDouble();
    QJsonObject counts;
    for (const auto& [name, spy] : diagnostics.counters) counts[name] = counts[name].toInt() + spy->count();
    result["counts"] = counts;
    const auto path = qEnvironmentVariable("PERF_CAPTURE");
    QJsonArray state;
    inspectScene(window->contentItem(), result, path.isEmpty() ? nullptr : &state);
    if (!path.isEmpty()) {
      result["state"] = state;
      if (!window->grabWindow().save(path)) qFatal("Capture failed");
    }
  }
  for (auto& [key, spy] : spies) result[key] = spy->count();
  for (const auto* name : {"created", "destroyed", "changes", "resolutions", "paths", "deliveries"}) {
    if (window->property(name).isValid()) result[name] = window->property(name).toInt();
  }
  if (mode == "footprint") {
    result["control_palettes"] = countPalettes(window->contentItem());
  }
  if (mode != "memory") publish(result);
}
}  // namespace

void measureCreation(QJsonObject& result, QElapsedTimer& timer);

void profileScene(QJsonObject& result, QElapsedTimer& timer) {
  if (QCoreApplication::arguments().at(1) == "creation") {
    measureCreation(result, timer);
    publish(result);
    return;
  }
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
