// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include <QAbstractEventDispatcher>
#include <QDateTime>
#include <QGenericPlugin>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickWindow>
#include <QTimer>

namespace {
class Observer final : public QObject {
  Q_OBJECT
 public:
  Observer() {
    qApp->installEventFilter(this);
    connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::awake, this, [this] {
      if (active_) ++awake_;
    });
    boundary_.setTimerType(Qt::PreciseTimer);
    boundary_.setSingleShot(true);
    connect(&boundary_, &QTimer::timeout, this, [this] {
      if (active_) {
        active_ = false;
        marker("idleEnd");
        QJsonObject result{{"awake", awake_},
                           {"timers", timers_},
                           {"providers", providers_.size()},
                           {"polls", polls_},
                           {"revisions", revisions_},
                           {"paints", paints_},
                           {"updates", updates_},
                           {"swaps", swaps_.load()},
                           {"start_ms", start_},
                           {"end_ms", QDateTime::currentMSecsSinceEpoch()}};
        for (auto* window : QGuiApplication::topLevelWindows()) {
          for (auto* child : window->findChildren<QObject*>()) {
            if (child->property("running").toBool()) {
              const QString name = child->metaObject()->className();
              running_[name] = running_[name].toInt() + 1;
            }
          }
          for (const auto* key : {"effectiveChanges", "animations", "resolved", "changes"}) {
            result[key] = result[key].toInt() + window->property(key).toInt();
          }
        }
        result["running"] = running_;
        puts(QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
        fflush(stdout);
        qApp->quit();
        return;
      }
      for (auto* window : QGuiApplication::topLevelWindows()) {
        if (auto* quick = qobject_cast<QQuickWindow*>(window)) {
          connect(quick, &QQuickWindow::frameSwapped, this, [this] { ++swaps_; }, Qt::DirectConnection);
        }
      }
      marker("idleBegin");
      if (qEnvironmentVariableIsSet("IDLE_WATCHER")) {
        fputs("P5_WATCH_READY\n", stderr);
        fflush(stderr);
      }
      start_ = QDateTime::currentMSecsSinceEpoch();
      active_ = true;
      boundary_.start(qEnvironmentVariableIntValue("IDLE_DURATION"));
    });
    // Plugin construction precedes QML loading. Start settling only once
    // the application enters the event loop, even under a debugger.
    QTimer::singleShot(0, this, [this] { boundary_.start(qEnvironmentVariableIntValue("IDLE_SETTLE")); });
  }

 private slots:
  void revision() {
    if (active_) ++revisions_;
  }

 private:
  static void marker(const char* method) {
    if (qEnvironmentVariableIsSet("IDLE_PAGE"))
      QMetaObject::invokeMethod(QGuiApplication::topLevelWindows().first(), method);
  }

  bool eventFilter(QObject* obj, QEvent* event) override {
    if (active_) {
      paints_ += event->type() == QEvent::Paint;
      updates_ += event->type() == QEvent::UpdateRequest;
    }
    if (event->type() != QEvent::Timer || obj == &boundary_) return false;
    auto* timer = qobject_cast<QTimer*>(obj);
    auto* owner = obj->parent();
    if (timer && owner && owner->inherits("HnIconProvider")) {
      if (!providers_.contains(owner)) {
        providers_.insert(owner);
        connect(owner, &QObject::destroyed, this, [this, owner] { providers_.remove(owner); });
        connect(owner, SIGNAL(themeRevisionChanged()), this, SLOT(revision()));
      }
      if (qEnvironmentVariableIsSet("IDLE_SUPPRESS")) {
        timer->stop();
        return true;
      }
      if (active_) ++polls_;
    }
    if (active_) {
      QString key = obj->metaObject()->className();
      if (owner) key += QStringLiteral(" parent=") + owner->metaObject()->className();
      if (timer) key += QStringLiteral(" %1ms").arg(timer->interval());
      timers_[key] = timers_[key].toInt() + 1;
    }
    return false;
  }

  QTimer boundary_;
  QSet<QObject*> providers_;
  QJsonObject timers_;
  QJsonObject running_;
  bool active_ = false;
  qint64 start_ = 0;
  std::atomic<int> swaps_{0};
  int awake_ = 0;
  int polls_ = 0;
  int revisions_ = 0;
  int paints_ = 0;
  int updates_ = 0;
};
}  // namespace

class IdlePlugin final : public QGenericPlugin {
  Q_OBJECT
  Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "idle_observer.json")
 public:
  QObject* create(const QString&, const QString&) override { return new Observer(); }
};
#include "idle_observer.moc"
