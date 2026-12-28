// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTest>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <cstdio>
#include <holonight/document_watcher.h>
#include <malloc.h>
#include <memory>

// Stable diagnostic breakpoint, outside the timed desktop plugin.
extern "C" Q_NEVER_INLINE void lifecycleCheckpoint(int cycle) {
  Q_UNUSED(cycle)
  std::atomic_signal_fence(std::memory_order_seq_cst);
}

namespace {
void drain() {
  QCoreApplication::processEvents();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}

// One record per live identity. Aggregate destroyed identities by type and direct owner.
class Census : public QObject {
 public:
  QJsonObject created, destroyed;
  qreal dpr = 0;
  QSet<QObject*> live;
  void track(QObject* obj) {
    if (!obj || live.contains(obj)) return;
    live.insert(obj);
    // Generated QML type suffixes change with every engine.
    static const QRegularExpression suffix{"(?<=_QML_)\\d+|(?<=_QMLTYPE_)\\d+"};
    auto key = QString(obj->metaObject()->className()) + "/" +
               (obj->parent() ? obj->parent()->metaObject()->className() : "root");
    key.remove(suffix);
    created[key] = created[key].toInt() + 1;
    connect(obj, &QObject::destroyed, this, [this, key, obj] {
      live.remove(obj);
      destroyed[key] = destroyed[key].toInt() + 1;
    });
  }
  void tree(QObject* obj) {
    track(obj);
    for (auto* child : obj->findChildren<QObject*>()) track(child);
  }
  void sample(int cycle, const QString& phase, QObject* root, int callbacks) {
    QJsonObject timers, details;
    for (auto* obj : live) {
      if (auto* timer = qobject_cast<QTimer*>(obj); timer && timer->isActive()) {
        const QString key = QString(timer->parent() ? timer->parent()->metaObject()->className() : "root") + "/" +
                            QString::number(timer->interval());
        timers[key] = timers[key].toInt() + 1;
      }
    }
    if (phase == "watching") {
      details["path"] = qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE");
      details["observers"] = 1;
    }
    if (root) {
      for (auto* key : {"created", "destroyed", "live", "peak", "pooled", "reused", "reassigned", "resolved"})
        if (root->property(key).isValid()) details[key] = QJsonValue::fromVariant(root->property(key));
    }
    QJsonObject data{{"cycle", cycle},
                     {"phase", phase},
                     {"created", created},
                     {"destroyed", destroyed},
                     {"live", live.size()},
                     {"timers", timers},
                     {"callbacks", callbacks},
                     {"details", details},
                     {"windows", QGuiApplication::allWindows().size()},
                     {"heap", qint64(mallinfo2().uordblks)},
                     {"qt", qVersion()},
                     {"dpr", dpr}};
    lifecycleCheckpoint(cycle);
    puts(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
    fflush(stdout);
    if (getchar() != '+') qFatal("Missing acknowledgement");
  }
};

class Watcher : public Holonight::DocumentWatcher {
 public:
  using DocumentWatcher::DocumentWatcher;
  int observers() const { return receivers(SIGNAL(documentChanged())); }
};

void observeWatcher(int& callbacks, Census& census, int cycle) {
  Watcher watcher(qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE"));
  census.track(&watcher);
  watcher.refresh();
  const int before = callbacks;
  {
    QObject observer;
    QObject::connect(&watcher, &Watcher::documentChanged, &observer, [&] { ++callbacks; });
    if (watcher.observers() != 1) qFatal("Unexpected receiver count");
    if (cycle == 1 || cycle % 25 == 0) census.sample(cycle, "watching", nullptr, callbacks);
    watcher.documentChanged();
  }
  watcher.documentChanged();
  if (watcher.observers() || callbacks != before + 1) qFatal("Observer survived");
}

void traverse(QObject* root, bool navigation) {
  auto* view = root->property("view").value<QObject*>();
  if (!view || (navigation && view->property("cacheBuffer").toInt() != 640)) qFatal("Missing list");
  for (int i = 1; i <= 120; ++i) {
    const int position = std::min(i, 120 - i);
    const double distance =
        navigation ? view->property("contentHeight").toDouble() - view->property("height").toDouble() : 1440;
    if (distance <= 0) qFatal("Empty traversal");
    view->setProperty("contentY", position * distance / 60);
    if (!QMetaObject::invokeMethod(view, "forceLayout")) qFatal("List layout");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }
}

QObject* create(QQmlEngine* engine, const QUrl& url, Census& census) {
  QQmlComponent component(engine, url);
  auto* root = component.create();
  if (!root) qFatal("%s", qPrintable(component.errorString()));
  auto* window = qobject_cast<QQuickWindow*>(root);
  // Fractional Wayland scaling is negotiated per surface. The screen DPR rounds up.
  if (window && !census.dpr && window->isVisible() && qEnvironmentVariableIsSet("P6_VERIFY_SCALE")) {
    if (!QTest::qWaitForWindowExposed(window)) qFatal("Scale window not exposed");
    census.dpr = window->devicePixelRatio();
  }
  census.tree(root);
  if (auto* provider = root->property("provider").value<QObject*>()) census.tree(provider);
  return root;
}
}  // namespace

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  if (argc != 4) return 2;
  app.setQuitOnLastWindowClosed(false);
  const QString scenario = argv[1];
  const int count = QString(argv[2]).toInt();
  const auto url = QUrl::fromLocalFile(argv[3]);
  QIcon::setThemeSearchPaths({url.adjusted(QUrl::RemoveFilename).toLocalFile()});
  QIcon::setThemeName("Fixture");
  Census census;
  int callbacks = 0;
  std::unique_ptr<QQmlEngine> engine;
  QPointer<QObject> root;
  const bool recreate = scenario.startsWith("L8");
  const bool keep = scenario.endsWith("Reuse") || scenario.startsWith("L5") || scenario == "L6" || scenario == "L3";
  QObject retained;
  census.sample(0, "start", nullptr, 0);
  for (int i = 1; i <= count; ++i) {
    if (scenario == "retain" || scenario == "bounded") {
      if (i == 1 || scenario == "retain") census.track(new QObject(&retained));
    } else if (scenario == "L9") {
      observeWatcher(callbacks, census, i);
    } else if (scenario == "L1Widgets") {
      QWidget widget;
      census.track(&widget);
      widget.show();
      drain();
      widget.close();
    } else if (scenario != "L0Empty") {
      if (!engine) {
        engine = std::make_unique<QQmlEngine>();
        census.track(engine.get());
      }
      if (scenario == "L7Pressure") engine->rootContext()->setContextProperty("serial", i);
      if (!root) root = create(engine.get(), url, census);
      if (scenario.startsWith("L2")) {
        auto* popup = root->property("popup").value<QObject*>();
        if (!popup) qFatal("Missing popup");
        for (auto* method : {"open", "close"}) {
          if (!QMetaObject::invokeMethod(popup, method)) qFatal("Popup invocation");
          const bool opening = QString(method) == "open";
          if (!QTest::qWaitFor(
                  [&] { return opening ? popup->property("opened").toBool() : !popup->property("visible").toBool(); },
                  3000))
            qFatal("Popup state");
          census.tree(root);
        }
      } else if (scenario == "L3") {
        for (int page : {1, 2, 0}) {
          QPointer<QObject> previous = root->property("current").value<QObject*>();
          root->setProperty("page", page);
          drain();
          census.tree(root);
          if (previous || root->property("loaded").toInt() != page) qFatal("Page replacement");
        }
      } else if (scenario.startsWith("L4")) {
        if (root->property("items").toInt() != 100) qFatal("Control count");
      } else if (scenario.startsWith("L5") || scenario == "L6") {
        if (i == 1) {
          auto* window = qobject_cast<QQuickWindow*>(root.data());
          window->show();
          if (!QTest::qWaitForWindowExposed(window)) qFatal("Unexposed list");
          census.dpr = window->devicePixelRatio();
          drain();
        }
        traverse(root, scenario == "L6");
      } else if (scenario == "L8Pair") {
        QQmlEngine other;
        census.track(&other);
        std::unique_ptr<QObject> consumer(create(&other, url, census));
        if (consumer->property("provider") == root->property("provider")) qFatal("Shared singleton");
      } else if (scenario.startsWith("L7") || scenario == "L8Sync") {
        if (!QTest::qWaitFor([&] { return root->property("resolved").toBool(); }, 3000)) qFatal("Icon readiness");
      } else if (scenario != "L8Outstanding") {
        drain();
      }
      if (!keep) {
        root->deleteLater();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (root) qFatal("Root survived");
      }
      if (recreate) engine.reset();
    }
    drain();
    if (i == 1 || i == 5 || i % 25 == 0 || i == count) {
      if (root) census.tree(root);
      census.sample(i, "cycle", root, callbacks);
    }
  }
  delete root.data();
  qDeleteAll(retained.children());
  drain();
  census.sample(count, "unloaded", nullptr, callbacks);
  if (engine) engine->collectGarbage();
  drain();
  census.sample(count, "gc", nullptr, callbacks);
  engine.reset();
  QTest::qWait(50);
  drain();
  census.sample(count, "teardown", nullptr, callbacks);
  malloc_trim(0);
  census.sample(count, "trim", nullptr, callbacks);
  return 0;
}
